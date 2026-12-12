#include "VideoDock.h"

#include <cmath>

static juce::String clock(double s)
{
    if (!(s > 0))
        s = 0;
    const int m = (int)(s / 60);
    return juce::String(m) + ":" + juce::String(s - m * 60.0, 1).paddedLeft('0', 4);
}

static juce::String modeName(int mode, int n)
{
    if (mode == 2) return "GRID " + juce::String(n);
    if (mode == 3) return "LAYERS " + juce::String(n);
    return "ONE PICTURE";
}

// ---------------------------------------------------------------- the picture

MonitorView::MonitorView(tobo::Monitor &m) : m_monitor(m)
{
    setOpaque(true);
    m_monitor.addChangeListener(this);
}

MonitorView::~MonitorView()
{
    m_monitor.removeChangeListener(this);
    m_monitor.removeClient(this);
}

void MonitorView::refreshClient()
{
    if (!isShowing() || getWidth() < 8 || getHeight() < 8) {
        m_monitor.removeClient(this);
        return;
    }
    const float s = juce::Component::getApproximateScaleFactorForComponent(this);
    m_monitor.setClient(this, (int)std::lround(getWidth() * s), (int)std::lround(getHeight() * s));
}

void MonitorView::paint(juce::Graphics &g)
{
    g.fillAll(juce::Colours::black);
    const tobo::Monitor::Status st = m_monitor.status();
    const juce::Image img = m_monitor.image();
    if (img.isValid() && st.picture) {
        g.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
        g.drawImage(img, getLocalBounds().toFloat(), juce::RectanglePlacement::centred);
        return;
    }
    g.setColour(theme::dim);
    g.setFont(theme::font(juce::jlimit(12.0f, 22.0f, (float)getHeight() / 12.0f)));
    juce::String msg = "NO VIDEO";
    if (st.file.isNotEmpty() && !st.video)
        msg = "THIS SAMPLE HAS NO PICTURE";
    else if (st.video && st.width <= 0)
        msg = "THIS VIDEO COULD NOT BE OPENED";
    g.drawText(msg, getLocalBounds(), juce::Justification::centred, false);
}

// ---------------------------------------------------------------- the file to drag

void FileChip::setFile(const juce::File &f)
{
    m_file = f;
    repaint();
}

void FileChip::paint(juce::Graphics &g)
{
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(theme::cyan);
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(theme::cyan.brighter(0.35f));
    g.fillRoundedRectangle(r.withHeight(3.0f), 1.5f);
    g.setColour(juce::Colour(0xff101114));
    g.setFont(theme::font(11.5f, true));
    g.drawText("DRAG INTO LIVE:  " + m_file.getFileName(), getLocalBounds().reduced(8, 0).translated(0, 1), juce::Justification::centredLeft, true);
}

void FileChip::mouseDrag(const juce::MouseEvent &e)
{
    if (m_dragging || e.getDistanceFromDragStart() < 4 || !m_file.existsAsFile())
        return;
    m_dragging = true;
    juce::Component::SafePointer<FileChip> safe(this);
    juce::DragAndDropContainer::performExternalDragDropOfFiles({m_file.getFullPathName()}, false, this, [safe] {
        if (safe != nullptr)
            safe->m_dragging = false;
    });
}

// ---------------------------------------------------------------- a step up or down

void StepButton::paintButton(juce::Graphics &g, bool over, bool down)
{
    getLookAndFeel().drawButtonBackground(g, *this, findColour(juce::TextButton::buttonColourId), over, down);
    const float cx = (float)getWidth() * 0.5f, cy = (float)getHeight() * 0.5f, d = m_up ? -1.0f : 1.0f;
    juce::Path p;
    p.addTriangle(cx - 5.0f, cy - 3.0f * d, cx + 5.0f, cy - 3.0f * d, cx, cy + 3.5f * d);
    g.setColour(theme::text.withAlpha(isEnabled() ? 1.0f : 0.3f));
    g.fillPath(p);
}

// ---------------------------------------------------------------- the dock

namespace {
constexpr int kPad = 12;
constexpr int kInner = VideoDock::kWidth - 2 * kPad;
constexpr int kMonY = 40, kMonH = 189;
constexpr int kLayY = 280;
constexpr int kCapY = 376;
constexpr int kExpY = 466;
constexpr int kLabel = 58;
}

VideoDock::VideoDock(ToboProcessor &p) : m_proc(p), m_monitor(p.monitor())
{
    setLookAndFeel(&m_look);
    setOpaque(true);
    addAndMakeVisible(m_monitor);
    for (juce::Button *b : {(juce::Button *)&m_popout, (juce::Button *)&m_scopeAll, (juce::Button *)&m_scopeThis, (juce::Button *)&m_up,
                            (juce::Button *)&m_down, (juce::Button *)&m_capture, (juce::Button *)&m_export, (juce::Button *)&m_show}) {
        addAndMakeVisible(b);
        b->setWantsKeyboardFocus(false);
    }
    for (juce::ComboBox *c : {&m_blend, &m_silent, &m_size, &m_fps, &m_audio}) {
        addAndMakeVisible(c);
        c->setWantsKeyboardFocus(false);
    }
    addAndMakeVisible(m_opacity);
    addChildComponent(m_chip);
    m_show.setVisible(false);

    m_opacity.setSliderStyle(juce::Slider::LinearHorizontal);
    m_opacity.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    m_opacity.setRange(0.0, 100.0, 1.0);
    m_opacity.setDoubleClickReturnValue(true, 100.0);
    m_opacity.setWantsKeyboardFocus(false);
    m_blend.addItemList({"Normal", "Screen", "Add", "Multiply", "Lighten", "Darken", "Difference"}, 1);
    m_silent.addItemList({"Auto", "Keep picture", "Hide picture"}, 1);

    m_size.addItemList({"Source size", "1920 x 1080", "1280 x 720", "1080 x 1920 (9:16)", "1080 x 1080 (1:1)"}, 1);
    m_fps.addItemList({"Source fps", "24 fps", "25 fps", "30 fps", "50 fps", "60 fps"}, 1);
    m_audio.addItemList({"Sampler output", "Audio file...", "None"}, 1);
    const UiSettings &u = m_proc.ui();
    m_size.setSelectedId(u.exportSize + 1, juce::dontSendNotification);
    m_fps.setSelectedId(u.exportFps + 1, juce::dontSendNotification);
    showAudioName();

    m_scopeAll.onClick = [this] { setScope(0); };
    m_scopeThis.onClick = [this] { setScope(1); };
    m_up.onClick = [this] {
        tobo::Stage::get().move(m_proc.member(), 1);
        refresh();
    };
    m_down.onClick = [this] {
        tobo::Stage::get().move(m_proc.member(), -1);
        refresh();
    };
    m_opacity.onValueChange = [this] { lookChanged(); };
    m_blend.onChange = [this] { lookChanged(); };
    m_silent.onChange = [this] { lookChanged(); };
    m_size.onChange = [this] {
        m_proc.ui().exportSize = m_size.getSelectedId() - 1;
        m_proc.applyMonitorAspect();
    };
    m_fps.onChange = [this] { m_proc.ui().exportFps = m_fps.getSelectedId() - 1; };
    m_audio.onChange = [this] { audioChoiceChanged(); };
    m_popout.onClick = [this] { m_proc.showMonitorWindow(!m_proc.monitorWindowShown()); };
    m_capture.onClick = [this] { captureClicked(); };
    m_export.onClick = [this] { exportClicked(); };
    m_show.onClick = [this] {
        if (m_lastOut.existsAsFile())
            m_lastOut.revealToUser();
    };

    m_proc.applyMonitorAspect();
    refresh();
    startTimerHz(10);
}

VideoDock::~VideoDock()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void VideoDock::layoutChanged()
{
    m_monitor.refreshClient();
}

void VideoDock::resized()
{
    m_popout.setBounds(kWidth - kPad - 74, 10, 74, 22);
    m_scopeAll.setBounds(kPad + 74, 10, 102, 22);
    m_scopeThis.setBounds(kPad + 178, 10, 76, 22);
    m_monitor.setBounds(kPad, kMonY, kInner, kMonH);

    m_up.setBounds(kWidth - kPad - 56, kLayY, 26, 22);
    m_down.setBounds(kWidth - kPad - 26, kLayY, 26, 22);
    m_opacity.setBounds(kPad + kLabel, kLayY + 28, kInner - kLabel - 44, 22);
    m_blend.setBounds(kPad + kLabel, kLayY + 56, 104, 24);
    m_silent.setBounds(kPad + 222, kLayY + 56, kInner - 222, 24);

    m_capture.setBounds(kPad, kCapY + 28, 132, 28);

    m_size.setBounds(kPad + kLabel, kExpY + 28, 166, 24);
    m_fps.setBounds(kPad + kLabel + 172, kExpY + 28, kInner - kLabel - 172, 24);
    m_audio.setBounds(kPad + kLabel, kExpY + 56, kInner - kLabel, 24);
    m_export.setBounds(kPad, kExpY + 86, kInner, 30);
    m_show.setBounds(kPad, kExpY + 140, 124, 22);
    m_chip.setBounds(kPad + 132, kExpY + 140, kInner - 132, 22);
    layoutChanged();
}

void VideoDock::paint(juce::Graphics &g)
{
    g.fillAll(theme::panel);
    g.setColour(theme::line);
    g.fillRect(0, 0, 1, getHeight());

    theme::tag(g, juce::Rectangle<float>((float)kPad, 10.0f, 66.0f, 22.0f), "VIDEO", theme::lilac);
    g.setColour(theme::well);
    g.fillRect(m_monitor.getBounds().expanded(1));

    g.setColour(theme::text);
    g.setFont(theme::font(13.0f));
    g.drawText(m_info1, kPad, kMonY + kMonH + 5, kInner, 17, juce::Justification::centredLeft, true);
    g.setColour(theme::dim);
    g.setFont(theme::font(12.0f));
    g.drawText(m_info2, kPad, kMonY + kMonH + 22, kInner, 16, juce::Justification::centredLeft, true);

    // ---- the stack
    g.setColour(theme::line);
    g.fillRect(kPad, kLayY - 9, kInner, 1);
    theme::tag(g, juce::Rectangle<float>((float)kPad, (float)kLayY, 66.0f, 22.0f), "STACK", theme::cyan);
    g.setColour(theme::text);
    g.setFont(theme::font(13.0f, true));
    g.drawText(m_place, kPad + 76, kLayY, kInner - 76 - 62, 22, juce::Justification::centredLeft, true);
    g.setColour(theme::dim);
    g.setFont(theme::font(11.5f, true));
    g.drawText("OPACITY", kPad, kLayY + 28, kLabel - 2, 22, juce::Justification::centredLeft, false);
    g.drawText("BLEND", kPad, kLayY + 56, kLabel - 2, 24, juce::Justification::centredLeft, false);
    g.drawText("SILENT", kPad + 172, kLayY + 56, 48, 24, juce::Justification::centredLeft, false);
    g.setColour(m_opacity.isEnabled() ? theme::text : theme::dim);
    g.setFont(theme::font(12.0f));
    g.drawText(juce::String((int)std::lround(m_opacity.getValue())) + "%", kWidth - kPad - 40, kLayY + 28, 40, 22, juce::Justification::centredRight, false);

    // ---- capture
    g.setColour(theme::line);
    g.fillRect(kPad, kCapY - 9, kInner, 1);
    theme::tag(g, juce::Rectangle<float>((float)kPad, (float)kCapY, 84.0f, 22.0f), "CAPTURE", theme::peach);
    {
        const juce::Rectangle<int> r(kPad + 142, kCapY + 28, kInner - 142, 28);
        if (m_capLive) {
            const bool on = (m_blink / 5) % 2 == 0;
            g.setColour(theme::red.withAlpha(on ? 1.0f : 0.35f));
            g.fillEllipse((float)r.getX(), (float)r.getCentreY() - 5.0f, 10.0f, 10.0f);
        }
        g.setColour(theme::text);
        g.setFont(theme::font(13.0f, true));
        g.drawText(m_capStatus, r.withTrimmedLeft(m_capLive ? 16 : 0), juce::Justification::centredLeft, true);
    }
    g.setColour(theme::dim);
    g.setFont(theme::font(11.5f));
    g.drawFittedText(m_capHint, kPad, kCapY + 60, kInner, 16, juce::Justification::centredLeft, 1, 0.75f);

    // ---- export
    g.setColour(theme::line);
    g.fillRect(kPad, kExpY - 9, kInner, 1);
    theme::tag(g, juce::Rectangle<float>((float)kPad, (float)kExpY, 76.0f, 22.0f), "EXPORT", theme::pink);
    g.setColour(theme::dim);
    g.setFont(theme::font(11.5f, true));
    g.drawText("SIZE", kPad, kExpY + 28, kLabel - 2, 24, juce::Justification::centredLeft, false);
    g.drawText("AUDIO", kPad, kExpY + 56, kLabel - 2, 24, juce::Justification::centredLeft, false);

    const juce::Rectangle<int> bar(kPad, kExpY + 120, kInner, 16);
    if (m_proc.exporter().running()) {
        g.setColour(theme::well);
        g.fillRoundedRectangle(bar.toFloat(), 3.0f);
        g.setColour(theme::pink);
        g.fillRoundedRectangle(bar.toFloat().withWidth(std::max(4.0f, (float)bar.getWidth() * m_proc.exporter().progress())), 3.0f);
        g.setColour(theme::text);
        g.setFont(theme::font(11.0f, true));
        g.drawText(juce::String((int)std::floor(m_proc.exporter().progress() * 100.0f)) + "%", bar, juce::Justification::centred, false);
    } else {
        g.setColour(m_expError ? theme::red : theme::dim);
        g.setFont(theme::font(12.0f));
        g.drawText(m_expStatus, bar, juce::Justification::centredLeft, true);
    }
}

void VideoDock::timerCallback()
{
    ++m_blink;
    refresh();
}

void VideoDock::refresh()
{
    using S = tobo::Capture::State;
    tobo::Stage &stage = tobo::Stage::get();
    const tobo::Stage::Summary sum = stage.summary();
    const bool all = m_proc.ui().scope == 0;
    const bool multi = all && sum.samplers > 1;        // more than this one is shown, captured and exported

    const tobo::Monitor::Status st = m_proc.monitor().status();
    const bool videoOk = st.video && st.width > 0;
    if (m_proc.loadError().isNotEmpty()) {
        m_info1 = "The sampler did not start";
        m_info2 = m_proc.loadError();
    } else if (st.file.isEmpty()) {
        m_info1 = "No sample loaded";
        m_info2 = st.picture ? "The picture is the other samplers'" : "Load a video file in the sampler to see it here";
    } else {
        m_info1 = st.file;
        if (videoOk)
            m_info2 = juce::String(st.width) + " x " + juce::String(st.height) + "   " + juce::String(st.fps, 2) + " fps   " +
                      (st.mode > 0 ? modeName(st.mode, st.n) : juce::String()) + (multi ? "   " + juce::String(sum.samplers) + " SAMPLERS" : juce::String());
        else if (st.video)
            m_info2 = "This video could not be opened";
        else
            m_info2 = st.picture ? "Sound only: the picture is the other samplers'" : "Sound only: no picture to show";
    }

    // ---- the stack
    m_scopeAll.setToggleState(all, juce::dontSendNotification);
    m_scopeThis.setToggleState(!all, juce::dontSendNotification);
    {
        int index = 0, count = 1;
        bool keeps = true;
        stage.place(m_proc.member(), index, count, keeps);
        const tobo::LayerSettings ls = stage.settings(m_proc.member());
        if (!all)
            m_place = "SHOWN ALONE";
        else if (count < 2)
            m_place = "THE ONLY SAMPLER";
        else
            m_place = juce::String(index == count - 1 ? "FRONT   " : index == 0 ? "BACK   " : "") + juce::String(index + 1) + " OF " + juce::String(count);
        m_up.setEnabled(all && index < count - 1);
        m_down.setEnabled(all && index > 0);
        m_opacity.setEnabled(all);
        m_blend.setEnabled(all);
        m_silent.setEnabled(all);
        if (!m_opacity.isMouseButtonDown())
            m_opacity.setValue(ls.opacity * 100.0, juce::dontSendNotification);
        m_blend.setSelectedId(ls.blend + 1, juce::dontSendNotification);
        // Left to itself, the lowest sampler with pictures keeps its picture between notes and the ones above it do not.
        const juce::String autoName = keeps ? "Auto (keep)" : "Auto (hide)";
        if (m_silent.getItemText(0) != autoName)
            m_silent.changeItemText(1, autoName);
        m_silent.setSelectedId(ls.silent + 1, juce::dontSendNotification);
    }

    // ---- capture
    tobo::Capture &cap = m_proc.capture();
    const auto take = cap.take();
    const S state = all ? sum.state : cap.state();
    const bool anyTake = all ? sum.takes > 0 : take != nullptr;
    const bool canArm = all ? sum.withVideo > 0 : videoOk;
    const juce::String message = all ? sum.message : cap.message();
    m_canExport = (all ? sum.videoTakes > 0 : take != nullptr) && state == S::Idle;
    m_capLive = false;
    m_capHint = multi ? "Arm, then play in Live: every sampler is captured." : "Arm, then play in Live. Stopping Live ends the take.";
    switch (state) {
    case S::Idle:
        m_capture.setButtonText(anyTake ? "NEW CAPTURE" : multi ? "ARM ALL" : "ARM CAPTURE");
        m_capture.setEnabled(canArm && !m_proc.exporter().running());
        if (multi)
            m_capStatus = anyTake ? juce::String(sum.takes) + (sum.takes == 1 ? " TAKE  " : " TAKES  ") + clock(sum.takeSeconds) : juce::String();
        else
            m_capStatus = take ? "TAKE  " + clock(take->seconds()) + "   " + (take->nslot == 1 ? juce::String("ONE PICTURE") : modeName(take->layers ? 3 : 2, take->nslot))
                               : juce::String();
        if (message.isNotEmpty())
            m_capHint = message;
        else if (!canArm)
            m_capHint = multi ? "Capturing needs a video file loaded in a sampler." : "Capturing needs a video file loaded in the sampler.";
        else if (anyTake)
            m_capHint = multi ? "Ready to export. A new capture replaces the takes." : "Ready to export. A new capture replaces the take.";
        break;
    case S::Armed:
        m_capture.setButtonText("DISARM");
        m_capture.setEnabled(true);
        m_capStatus = "ARMED: press play";
        m_capLive = true;
        break;
    case S::Recording:
        m_capture.setButtonText("STOP");
        m_capture.setEnabled(true);
        m_capStatus = "REC  " + clock(all ? sum.seconds : cap.seconds());
        m_capLive = true;
        break;
    case S::Finishing:
        m_capture.setButtonText("STOP");
        m_capture.setEnabled(false);
        m_capStatus = "FINISHING";
        break;
    }
    m_capture.setColour(juce::TextButton::buttonColourId, m_capLive ? theme::red.darker(0.25f) : juce::Colour(0xff2c2e34));

    // ---- export
    tobo::Exporter &ex = m_proc.exporter();
    const bool running = ex.running();
    if (m_wasExporting && !running && ex.finished()) {
        const juce::String err = ex.error();
        m_expError = err.isNotEmpty() && err != "Cancelled.";
        m_lastOut = juce::File(juce::String::fromUTF8(ex.settings().outPath.c_str()));
        if (err.isEmpty()) {
            m_expStatus = "Saved " + m_lastOut.getFileName();
            m_chip.setFile(m_lastOut);
            m_chip.setVisible(true);
            m_show.setVisible(true);
        } else {
            m_expStatus = err;
        }
    }
    m_wasExporting = running;
    const bool ready = !running && (all ? sum.videoTakes > 0 : take != nullptr);
    m_export.setButtonText(running ? "CANCEL" : "EXPORT MP4...");
    m_export.setEnabled(running || m_canExport);
    m_export.setColour(juce::TextButton::buttonColourId, ready ? theme::pink : juce::Colour(0xff2c2e34));
    m_export.setColour(juce::TextButton::textColourOffId, ready ? theme::onBlock : theme::text);
    if (!running && !ready && m_expStatus.isEmpty())
        m_expStatus = "Capture a take first";
    else if (ready && m_expStatus == "Capture a take first")
        m_expStatus.clear();
    for (juce::ComboBox *c : {&m_size, &m_fps, &m_audio})
        c->setEnabled(!running);

    m_popout.setToggleState(m_proc.monitorWindowShown(), juce::dontSendNotification);
    repaint();
}

void VideoDock::setScope(int scope)
{
    if (m_proc.ui().scope != scope) {
        m_proc.ui().scope = scope;
        m_proc.applyMonitorAspect();
        m_proc.stateChanged();
    }
    refresh();
}

void VideoDock::lookChanged()
{
    tobo::Stage::get().setLook(m_proc.member(), m_opacity.getValue() / 100.0, m_blend.getSelectedId() - 1, m_silent.getSelectedId() - 1);
    m_proc.stateChanged();
    repaint();
}

void VideoDock::captureClicked()
{
    using S = tobo::Capture::State;
    tobo::Stage &stage = tobo::Stage::get();
    tobo::Capture &cap = m_proc.capture();
    const bool all = m_proc.ui().scope == 0;
    if ((all ? stage.summary().state : cap.state()) == S::Idle) {
        m_expStatus.clear();
        m_expError = false;
        if (all)
            stage.armAll();
        else
            cap.arm();
    } else if (all) {
        stage.stopAll();
    } else {
        cap.stop();
    }
    refresh();
}

// The combo box names the sound file once one is picked.
void VideoDock::showAudioName()
{
    const UiSettings &u = m_proc.ui();
    const juce::String name = juce::File(u.exportAudioFile).getFileName();
    m_audio.changeItemText(2, u.exportAudio == 1 && name.isNotEmpty() ? "File: " + name : juce::String("Audio file..."));
    m_audio.setSelectedId(u.exportAudio + 1, juce::dontSendNotification);
}

void VideoDock::audioChoiceChanged()
{
    const int choice = m_audio.getSelectedId() - 1;
    if (choice != 1) {
        m_proc.ui().exportAudio = choice;
        showAudioName();
        return;
    }
    juce::File start(m_proc.ui().exportAudioFile);
    if (!start.existsAsFile())
        start = juce::File::getSpecialLocation(juce::File::userMusicDirectory);
    m_chooser.reset(new juce::FileChooser("The sound for the video (it starts where the capture started)", start,
                                          "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.ogg;*.opus;*.wma;*.mp4;*.mov"));
    juce::Component::SafePointer<VideoDock> safe(this);
    m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe](const juce::FileChooser &fc) {
        if (safe == nullptr)
            return;
        const juce::File f = fc.getResult();
        UiSettings &u = safe->m_proc.ui();
        if (f.existsAsFile()) {
            u.exportAudioFile = f.getFullPathName();
            u.exportAudio = 1;
        } else if (!juce::File(u.exportAudioFile).existsAsFile()) {
            u.exportAudio = 0;
        } else {
            u.exportAudio = 1;
        }
        safe->showAudioName();
    });
}

void VideoDock::exportLayers(std::vector<tobo::ExportLayer> &out)
{
    out.clear();
    if (m_proc.ui().scope == 0) {
        tobo::Stage::get().exportLayers(out);
        return;
    }
    tobo::ExportLayer one;
    one.take = m_proc.capture().take();
    if (one.take)
        out.push_back(std::move(one));
}

void VideoDock::exportClicked()
{
    tobo::Exporter &ex = m_proc.exporter();
    if (ex.running()) {
        ex.cancel();
        return;
    }
    std::vector<tobo::ExportLayer> layers;
    exportLayers(layers);
    juce::File video;
    for (const tobo::ExportLayer &l : layers) {
        if (tobo::isVideoFile(l.take->videoPath)) {
            video = juce::File(juce::String::fromUTF8(l.take->videoPath.c_str()));
            break;
        }
    }
    if (video == juce::File())
        return;

    juce::File folder(m_proc.ui().exportFolder);
    if (!folder.isDirectory())
        folder = video.getParentDirectory();
    if (!folder.isDirectory())
        folder = juce::File::getSpecialLocation(juce::File::userMoviesDirectory);
    const juce::File suggestion = folder.getNonexistentChildFile(video.getFileNameWithoutExtension() + " - Bebo", ".mp4", true);

    m_chooser.reset(new juce::FileChooser("Export the video", suggestion, "*.mp4"));
    juce::Component::SafePointer<VideoDock> safe(this);
    m_chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                           [safe](const juce::FileChooser &fc) {
                               if (safe == nullptr)
                                   return;
                               juce::File f = fc.getResult();
                               if (f == juce::File())
                                   return;
                               if (!f.hasFileExtension("mp4"))
                                   f = f.withFileExtension("mp4");
                               safe->startExport(f);
                           });
}

void VideoDock::startExport(const juce::File &out)
{
    std::vector<tobo::ExportLayer> layers;
    exportLayers(layers);
    if (layers.empty())
        return;
    UiSettings &u = m_proc.ui();
    u.exportFolder = out.getParentDirectory().getFullPathName();

    tobo::ExportSettings s;
    ToboProcessor::exportSizeOf(u.exportSize, s.width, s.height);
    static const int rates[] = {0, 24, 25, 30, 50, 60};
    s.fpsNum = rates[juce::jlimit(0, 5, u.exportFps)];
    s.fpsDen = 1;
    s.audio = u.exportAudio;
    s.audioPath = u.exportAudioFile.toStdString();
    s.outPath = out.getFullPathName().toStdString();

    m_lastOut = out;
    m_chip.setVisible(false);
    m_show.setVisible(false);
    m_expError = false;
    m_expStatus.clear();
    if (!m_proc.exporter().start(std::move(layers), s)) {
        m_expStatus = "The export did not start";
        m_expError = true;
    }
    m_wasExporting = true;
    refresh();
}
