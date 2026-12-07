#include "Engine.h"
#include "MediaDecode.h"

#include "ysfx.hpp"          // (ysfx's inside: the VM, for the memory and for compiling a line of code)
#include "ysfx_gmem.hpp"

#include <chrono>
#include <cstring>

namespace tobo {

static std::atomic<uint32_t> g_instanceCounter{0};

static void logReporter(intptr_t userdata, ysfx_log_level level, const char *message)
{
    if (level == ysfx_log_error && userdata)
        *(std::string *)userdata += std::string(message) + "\n";
}

Engine::Engine() = default;

Engine::~Engine()
{
    m_quit = true;
    if (m_loader.joinable())
        m_loader.join();
    if (m_fx) {
        for (void *c : m_codes)
            if (c)
                NSEEL_code_free((NSEEL_CODEHANDLE)c);
        m_codes.clear();
        ysfx_free(m_fx);
    }
}

bool Engine::load(const std::string &jsfxPath)
{
    m_error.clear();
    ysfx_config_u config{ysfx_config_new()};
    ysfx_set_log_reporter(config.get(), &logReporter);
    ysfx_set_user_data(config.get(), (intptr_t)&m_error);
    // media through FFmpeg first; ysfx's own WAV and FLAC readers stay as a fallback when its libraries are missing
    ysfx_audio_format_t fmt = ffmpegAudioFormat();
    ysfx_register_audio_format(config.get(), &fmt);
    ysfx_register_builtin_audio_formats(config.get());
    ysfx_guess_file_roots(config.get(), jsfxPath.c_str());
    {
        // the pictures ("gfx/...") are looked for from the JSFX's own folder
        std::string dir = jsfxPath;
        size_t cut = dir.find_last_of("\\/");
        if (cut != std::string::npos)
            dir.resize(cut);
        ysfx_set_data_root(config.get(), dir.c_str());
    }

    m_fx = ysfx_new(config.get());
    if (!ysfx_load_file(m_fx, jsfxPath.c_str(), 0)) {
        if (m_error.empty())
            m_error = "could not read " + jsfxPath;
        return false;
    }
    // this instance's own shared memory: instances would otherwise share one video state, as they do in REAPER
    // (the name must be in place before compiling: the code is compiled against it)
    {
        char name[96];
        snprintf(name, sizeof(name), "ToboSampler_video_%p_%u", (void *)this, g_instanceCounter.fetch_add(1) + 1);
        m_gmemName = name;
        m_fx->source.main->header.options.gmem = m_gmemName;
    }
    if (!ysfx_compile(m_fx, 0)) {
        if (m_error.empty())
            m_error = "could not compile " + jsfxPath;
        return false;
    }
    ysfx_set_user_data(config.get(), 0);       // (m_error is filled by hand from here on)
    m_gmemCtx = get_gmem_address(m_fx);

    ysfx_set_sample_rate(m_fx, m_sampleRate);
    ysfx_set_block_size(m_fx, (uint32_t)m_blockSize);
    ysfx_set_midi_capacity(m_fx, 65536, true);
    ysfx_init(m_fx);

    m_sliders.clear();
    for (uint32_t i = 0; i < ysfx_max_sliders; ++i) {
        if (!ysfx_slider_exists(m_fx, i))
            continue;
        SliderInfo s;
        s.index = (int)i;
        s.name = ysfx_slider_get_name(m_fx, i);
        ysfx_slider_range_t r{};
        ysfx_slider_get_range(m_fx, i, &r);
        s.min = r.min; s.max = r.max; s.def = r.def; s.inc = r.inc;
        s.isEnum = ysfx_slider_is_enum(m_fx, i);
        if (s.isEnum) {
            uint32_t n = ysfx_slider_get_enum_names(m_fx, i, nullptr, 0);
            for (uint32_t k = 0; k < n; ++k)
                s.enumNames.emplace_back(ysfx_slider_get_enum_name(m_fx, i, k));
        }
        m_sliders.push_back(std::move(s));
    }

    // The loader's file opening (decoding a file takes too long for the audio thread, and for the panel): the JSFX
    // does it in @gfx, which REAPER also runs while the window is closed. Here a thread of its own does it, always;
    // gmem[95] = 1 tells @gfx to leave it alone (the JSFX's own switch).
    setGmem(95, 1);
    m_loaderCode = compile("lo_service();");
    if (m_loaderCode < 0)
        return false;
    m_ready = true;
    m_loader = std::thread([this] { loaderThread(); });
    return true;
}

void Engine::loaderThread()
{
    while (!m_quit.load()) {
        run(m_loaderCode);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

void Engine::prepare(double sampleRate, int blockSize)
{
    m_sampleRate = sampleRate;
    m_blockSize = blockSize;
    if (!m_fx)
        return;
    // (not ysfx_set_sample_rate: it asks for a new @init, which closes the files a load may be reading. The JSFX
    // reads srate every block and keeps nothing that depends on it.)
    std::lock_guard<std::mutex> lock(m_processLock);
    m_fx->sample_rate = sampleRate;
    m_fx->block_size = (uint32_t)blockSize;
    *m_fx->var.srate = sampleRate;
    *m_fx->var.samplesblock = (EEL_F)blockSize;
}

void Engine::sendMidi(int offset, const uint8_t *data, int size)
{
    if (!m_ready)
        return;
    ysfx_midi_event_t ev{};
    ev.bus = 0;
    ev.offset = (uint32_t)offset;
    ev.size = (uint32_t)size;
    ev.data = data;
    ysfx_send_midi(m_fx, &ev);
}

void Engine::process(const TimeInfo &time, float *const *outs, int numOuts, int numFrames)
{
    std::unique_lock<std::mutex> lock(m_processLock, std::try_to_lock);
    if (!m_ready || !lock.owns_lock()) {
        for (int c = 0; c < numOuts; ++c)
            memset(outs[c], 0, sizeof(float) * (size_t)numFrames);
        return;
    }
    ysfx_time_info_t ti{};
    ti.tempo = time.tempo;
    ti.playback_state = time.recording ? ysfx_playback_recording : time.playing ? ysfx_playback_playing : ysfx_playback_stopped;
    ti.time_position = time.timeSeconds;
    ti.beat_position = time.beatPosition;
    ti.time_signature[0] = (uint32_t)time.timeSigNum;
    ti.time_signature[1] = (uint32_t)time.timeSigDen;
    ysfx_set_time_info(m_fx, &ti);
    ysfx_process_float(m_fx, nullptr, outs, 0, (uint32_t)numOuts, (uint32_t)numFrames);
    // (the JSFX sends no MIDI: what it left in the output queue is dropped)
    ysfx_midi_event_t ev;
    while (ysfx_receive_midi(m_fx, &ev)) {}
}

// ---------------------------------------------------------------- sliders

double Engine::sliderValue(int index) const
{
    return m_fx ? ysfx_slider_get_value(m_fx, (uint32_t)index) : 0;
}

void Engine::setSliderValue(int index, double value)
{
    if (m_fx)
        ysfx_slider_set_value(m_fx, (uint32_t)index, value, false);
}

void Engine::fetchSliderChanges(uint64_t changed[4], uint64_t touched[4])
{
    for (uint8_t g = 0; g < 4; ++g) {
        changed[g] = m_fx ? (ysfx_fetch_slider_automations(m_fx, g) | ysfx_fetch_slider_changes(m_fx, g)) : 0;
        touched[g] = m_fx ? ysfx_fetch_slider_touches(m_fx, g) : 0;
    }
}

bool Engine::fetchWantUndoPoint()
{
    return m_fx && ysfx_fetch_want_undopoint(m_fx);
}

// ---------------------------------------------------------------- state

// "TOBS" | u32 version (1) | u32 slider count | { u32 index, f64 value } ... | u64 data size | data (@serialize)
std::vector<uint8_t> Engine::saveState()
{
    std::vector<uint8_t> out;
    if (!m_ready)
        return out;
    std::lock_guard<std::mutex> lock(m_processLock);
    ysfx_state_u st{ysfx_save_state(m_fx)};
    if (!st)
        return out;
    auto put = [&out](const void *p, size_t n) { const uint8_t *b = (const uint8_t *)p; out.insert(out.end(), b, b + n); };
    put("TOBS", 4);
    uint32_t ver = 1; put(&ver, 4);
    uint32_t n = st->slider_count; put(&n, 4);
    for (uint32_t i = 0; i < n; ++i) {
        put(&st->sliders[i].index, 4);
        put(&st->sliders[i].value, 8);
    }
    uint64_t ds = st->data_size; put(&ds, 8);
    if (ds)
        put(st->data, (size_t)ds);
    return out;
}

bool Engine::loadState(const uint8_t *data, size_t size)
{
    if (!m_ready || size < 12 || memcmp(data, "TOBS", 4) != 0)
        return false;
    size_t p = 4;
    auto get = [&](void *dst, size_t n) { if (p + n > size) return false; memcpy(dst, data + p, n); p += n; return true; };
    uint32_t ver = 0, n = 0;
    if (!get(&ver, 4) || ver != 1 || !get(&n, 4) || n > ysfx_max_sliders)
        return false;
    std::vector<ysfx_state_slider_t> sl(n);
    for (uint32_t i = 0; i < n; ++i)
        if (!get(&sl[i].index, 4) || !get(&sl[i].value, 8))
            return false;
    uint64_t ds = 0;
    if (!get(&ds, 8) || p + ds > size)
        return false;
    ysfx_state_t st{};
    st.sliders = sl.data();
    st.slider_count = n;
    st.data = const_cast<uint8_t *>(data + p);
    st.data_size = (size_t)ds;
    std::lock_guard<std::mutex> lock(m_processLock);
    return ysfx_load_state(m_fx, &st);
}

// ---------------------------------------------------------------- inside

double *Engine::var(const char *name)
{
    return m_fx ? ysfx_find_var(m_fx, name) : nullptr;
}

double Engine::readVar(const char *name)
{
    double *v = var(name);
    return v ? *v : 0;
}

double Engine::mem(uint32_t addr)
{
    return m_fx ? ysfx_read_vmem_single(m_fx, addr) : 0;
}

void Engine::setMem(uint32_t addr, double value)
{
    if (!m_fx)
        return;
    int valid = 0;
    EEL_F *p = NSEEL_VM_getramptr(m_fx->vm.get(), addr, &valid);
    if (p && valid > 0)
        *p = value;
}

static EEL_F *gmemSlot(void **ctx, uint32_t addr)
{
    if (!ctx)
        return nullptr;
    return __NSEEL_RAMAllocGMEM((EEL_F ***)ctx, addr);
}

double Engine::gmem(uint32_t addr)
{
    if (!m_fx)
        return 0;
    EEL_F *p = gmemSlot(m_gmemCtx, addr);
    return p ? *p : 0;
}

void Engine::setGmem(uint32_t addr, double value)
{
    if (!m_fx)
        return;
    EEL_F *p = gmemSlot(m_gmemCtx, addr);
    if (p)
        *p = value;
}

void Engine::readGmem(uint32_t addr, double *dest, uint32_t count)
{
    for (uint32_t i = 0; i < count; ++i)
        dest[i] = gmem(addr + i);
}

int Engine::compile(const char *code)
{
    if (!m_fx)
        return -1;
    NSEEL_VMCTX vm = m_fx->vm.get();
    NSEEL_CODEHANDLE h = NSEEL_code_compile_ex(vm, code, 0, NSEEL_CODE_COMPILE_FLAG_COMMONFUNCS);
    if (!h) {
        const char *err = NSEEL_code_getcodeerror(vm);
        m_error = std::string("compile: ") + (err ? err : "?") + " in: " + code;
        return -1;
    }
    m_codes.push_back(h);
    return (int)m_codes.size() - 1;
}

void Engine::run(int handle)
{
    if (handle >= 0 && handle < (int)m_codes.size() && m_codes[(size_t)handle])
        NSEEL_code_execute((NSEEL_CODEHANDLE)m_codes[(size_t)handle]);
}

std::string Engine::loadedPath()
{
    std::string s;
    if (!m_fx)
        return s;
    for (uint32_t i = 0; i < 4095; ++i) {
        int c = (int)gmem(5000 + i);
        if (c <= 0)
            break;
        s.push_back((char)(unsigned char)c);
    }
    return s;
}

void Engine::requestLoad(const std::string &pathUtf8)
{
    if (!m_fx)
        return;
    // the JSFX's own way in (what its Open Sample's file dialog script does): the path's characters, then the counter
    uint32_t n = (uint32_t)std::min<size_t>(pathUtf8.size(), 4095);
    for (uint32_t i = 0; i < n; ++i)
        setGmem(101 + i, (double)(unsigned char)pathUtf8[i]);
    setGmem(101 + n, 0);
    setGmem(99, 0);
    setGmem(100, gmem(100) + 1);
}

} // namespace tobo
