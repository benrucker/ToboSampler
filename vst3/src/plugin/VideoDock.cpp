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
    if (img.isValid() && st.video) {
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

// ---------------------------------------------------------------- the dock

namespace {
constexpr int kPad = 12;
constexpr int kInner = VideoDock::kWidth - 2 * kPad;
constexpr int kMonY = 40, kMonH = 189;
constexpr int kCapY = 280;
constexpr int kExpY = 388;
}

VideoDock::VideoDock(ToboProcessor &p) : m_proc(p), m_monitor(p.monitor())
{
    setLookAndFeel(&m_look);
    setOpaque(true);
    addAndMakeVisible(m_monitor);
    for (juce::Button *b : {(juce::Button *)&m_popout, (juce::Button *)&m_capture, (juce::Button *)&m_export, (juce::Button *)&m_show}) {
        addAndMakeVisible(b);
        b->setWantsKeyboardFocus(false);
    }
    for (juce::ComboBox *c : {&m_size, &m_fps, &m_audio}) {
        addAndMakeVisible(c);
        c->setWantsKeyboardFocus(false);
    }
    addChildComponent(m_chip);
    m_show.setVisible(false);

    m_size.addItemList({"Source", "1920 x 1080", "1280 x 720", "1080 x 1920 (vertical)", "1080 x 1080 (square)"}, 1);
    m_fps.addItemList({"Source", "24", "25", "30", "50", "60"}, 1);
    m_audio.addItemList({"Sampler output", "Audio file...", "None"}, 1);
    const UiSettings &u = m_proc.ui();
    m_size.setSelectedId(u.exportSize + 1, juce::dontSendNotification);
    m_fps.setSelectedId(u.exportFps + 1, juce::dontSendNotification);
    m_audio.setSelectedId(u.exportAudio + 1, juce::dontSendNotification);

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
    m_monitor.setBounds(kPad, kMonY, kInner, kMonH);
    m_capture.setBounds(kPad, kCapY + 30, 132, 30);
    int y = kExpY + 30;
    for (juce::ComboBox *c : {&m_size, &m_fps, &m_audio}) {
        c->setBounds(kPad + 58, y, kInner - 58, 24);
        y += 30;
    }
    m_export.setBounds(kPad, kExpY + 140, kInner, 30);
    m_show.setBounds(kPad, kExpY + 202, 124, 24);
    m_chip.setBounds(kPad + 132, kExpY + 202, kInner - 132, 24);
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
    g.drawText(m_info1, kPad, kMonY + kMonH + 6, kInner, 17, juce::Justification::centredLeft, true);
    g.setColour(theme::dim);
    g.setFont(theme::font(12.0f));
    g.drawText(m_info2, kPad, kMonY + kMonH + 23, kInner, 16, juce::Justification::centredLeft, true);

    // ---- capture
    g.setColour(theme::line);
    g.fillRect(kPad, kCapY - 9, kInner, 1);
    theme::tag(g, juce::Rectangle<float>((float)kPad, (float)kCapY, 84.0f, 22.0f), "CAPTURE", theme::peach);
    {
        const juce::Rectangle<int> r(kPad + 142, kCapY + 30, kInner - 142, 30);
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
    g.drawFittedText(m_capHint, kPad, kCapY + 64, kInner, 30, juce::Justification::topLeft, 2, 1.0f);

    // ---- export
    g.setColour(theme::line);
    g.fillRect(kPad, kExpY - 9, kInner, 1);
    theme::tag(g, juce::Rectangle<float>((float)kPad, (float)kExpY, 76.0f, 22.0f), "EXPORT", theme::pink);
    g.setColour(theme::dim);
    g.setFont(theme::font(11.5f, true));
    int y = kExpY + 30;
    for (const char *name : {"SIZE", "FPS", "AUDIO"}) {
        g.drawText(name, kPad, y, 56, 24, juce::Justification::centredLeft, false);
        y += 30;
    }
    if (m_proc.ui().exportAudio == 1) {
        g.setFont(theme::font(11.5f));
        const juce::String name = juce::File(m_proc.ui().exportAudioFile).getFileName();
        g.drawText(name + "  (starts where the capture started)", kPad + 58, kExpY + 119, kInner - 58, 16, juce::Justification::centredLeft, true);
    }

    const juce::Rectangle<int> bar(kPad, kExpY + 178, kInner, 16);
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
    const tobo::Monitor::Status st = m_proc.monitor().status();
    const bool videoOk = st.video && st.width > 0;
    if (m_proc.loadError().isNotEmpty()) {
        m_info1 = "The sampler did not start";
        m_info2 = m_proc.loadError();
    } else if (st.file.isEmpty()) {
        m_info1 = "No sample loaded";
        m_info2 = "Load a video file in the sampler to see it here";
    } else {
        m_info1 = st.file;
        if (videoOk)
            m_info2 = juce::String(st.width) + " x " + juce::String(st.height) + "   " + juce::String(st.fps, 2) + " fps   " +
                      (st.mode > 0 ? modeName(st.mode, st.n) : juce::String());
        else
            m_info2 = st.video ? "This video could not be opened" : "Sound only: no picture to show";
    }

    // ---- capture
    tobo::Capture &cap = m_proc.capture();
    const auto take = cap.take();
    using S = tobo::Capture::State;
    m_capLive = false;
    m_capHint = "Arm, then play in Live: the pictures and the sampler's sound are kept. Stopping the transport ends the take.";
    switch (cap.state()) {
    case S::Idle:
        m_capture.setButtonText(take ? "NEW CAPTURE" : "ARM CAPTURE");
        m_capture.setEnabled(videoOk && !m_proc.exporter().running());
        m_capStatus = take ? "TAKE  " + clock(take->seconds()) + "   " + (take->nslot == 1 ? juce::String("ONE PICTURE") : modeName(take->layers ? 3 : 2, take->nslot))
                           : juce::String();
        if (cap.message().isNotEmpty())
            m_capHint = cap.message();
        else if (!videoOk)
            m_capHint = "Capturing needs a video file loaded in the sampler.";
        else if (take)
            m_capHint = "The take is ready to export. A new capture replaces it.";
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
        m_capStatus = "REC  " + clock(cap.seconds());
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
    m_export.setButtonText(running ? "CANCEL" : "EXPORT MP4...");
    m_export.setEnabled(running || (take != nullptr && cap.state() == S::Idle));
    m_export.setColour(juce::TextButton::buttonColourId, (!running && take) ? theme::pink : juce::Colour(0xff2c2e34));
    m_export.setColour(juce::TextButton::textColourOffId, (!running && take) ? theme::onBlock : theme::text);
    if (!running && !take && m_expStatus.isEmpty())
        m_expStatus = "Capture a take first";
    else if (take && m_expStatus == "Capture a take first")
        m_expStatus.clear();
    for (juce::ComboBox *c : {&m_size, &m_fps, &m_audio})
        c->setEnabled(!running);

    m_popout.setToggleState(m_proc.monitorWindowShown(), juce::dontSendNotification);
    repaint();
}

void VideoDock::captureClicked()
{
    tobo::Capture &cap = m_proc.capture();
    if (cap.state() == tobo::Capture::State::Idle) {
        m_expStatus.clear();
        m_expError = false;
        cap.arm();
    } else {
        cap.stop();
    }
    refresh();
}

void VideoDock::audioChoiceChanged()
{
    const int choice = m_audio.getSelectedId() - 1;
    if (choice != 1) {
        m_proc.ui().exportAudio = choice;
        repaint();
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
            safe->m_audio.setSelectedId(1, juce::dontSendNotification);
        } else {
            u.exportAudio = 1;
        }
        safe->repaint();
    });
}

void VideoDock::exportClicked()
{
    tobo::Exporter &ex = m_proc.exporter();
    if (ex.running()) {
        ex.cancel();
        return;
    }
    const auto take = m_proc.capture().take();
    if (!take)
        return;

    const juce::File video(juce::String::fromUTF8(take->videoPath.c_str()));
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
    const auto take = m_proc.capture().take();
    if (!take)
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
    if (!m_proc.exporter().start(take, s)) {
        m_expStatus = "The export did not start";
        m_expError = true;
    }
    m_wasExporting = true;
    refresh();
}
