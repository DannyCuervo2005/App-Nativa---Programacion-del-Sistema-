#include <QAction>
#include <QApplication>
#include <QAudioBuffer>
#include <QAudioBufferInput>
#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioOutput>
#include <QAudioSource>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDialog>
#include <QElapsedTimer>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QIcon>
#include <QHash>
#include <QHBoxLayout>
#include <QImage>
#include <QInputDialog>
#include <QIODevice>
#include <QKeySequence>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QMediaPlayer>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QMediaFormat>
#include <QMediaRecorder>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QQueue>
#include <QProcess>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QSizePolicy>
#include <QSplitter>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QTextStream>
#include <QTime>
#include <QTimer>
#include <QLineEdit>
#include <QVideoWidget>
#include <QVideoFrame>
#include <QVideoFrameInput>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>

#include <opencv2/opencv.hpp>

namespace {
constexpr int TRACK_COUNT = 6;
const QString TRACK_NAMES[TRACK_COUNT] = {
    "V1 · Video", "V2 · Video", "V3 · Video",
    "A1 · Audio", "A2 · Audio", "A3 · Audio"
};

struct Clip {
    QString path;
    QString title;
    QString titleStyle = "Título";
    bool isTitle = false;
    bool hasVideo = true;
    bool hasAudio = false;
    double sourceIn = 0.0;
    double sourceOut = 0.0;
    double start = 0.0;
    double titleLength = 4.0;
    double speed = 1.0;
    double volumeStart = 1.0;
    double volumeEnd = 1.0;
    double audioFadeIn = 0.15;
    double audioFadeOut = 0.15;
    double zoomStart = 1.0;
    double zoomEnd = 1.0;
    double xStart = 0.0;
    double xEnd = 0.0;
    double yStart = 0.0;
    double yEnd = 0.0;
    double freezeLength = 0.0;
    int track = 0;
    int rotation = 0;
    int brightness = 0;
    int contrast = 100;
    int saturation = 100;
    QString filter = "Original";
    QString transition = "Corte";
    QString audioEffect = "Original";
    bool chromaKey = false;
    bool stabilize = false;
    bool freezeLastFrame = false;

    double contentLength() const {
        if (isTitle) return titleLength;
        const double sourceLength = std::max(0.05, sourceOut - sourceIn);
        return sourceLength / std::max(0.25, speed) +
               (freezeLastFrame ? freezeLength : 0.0);
    }
    double end() const { return start + contentLength(); }
    bool isAudioTrack() const { return track >= 3; }
};

struct Marker {
    double time = 0.0;
    QString name;
};

struct MediaInfo {
    double duration = 0.0;
    bool video = false;
    bool audio = false;
    int width = 0;
    int height = 0;
};

QString formatTime(double seconds) {
    const int total = std::max(0, int(std::floor(seconds + 0.5)));
    return QTime(0, 0).addSecs(total).toString("hh:mm:ss");
}

QString ffmpegExecutable(const QString &name) {
    QString path = QStandardPaths::findExecutable(name);
    if (!path.isEmpty()) return path;
    const QString prefix = qEnvironmentVariable("CONDA_PREFIX");
    const QStringList candidates = {
        prefix.isEmpty() ? QString() : prefix + "/bin/" + name,
        "/opt/homebrew/bin/" + name,
        "/usr/local/bin/" + name,
        "/opt/local/bin/" + name
    };
    for (const QString &candidate : candidates)
        if (!candidate.isEmpty() && QFileInfo::exists(candidate)) return candidate;
    return {};
}

QString filterEscape(const QString &value) {
    QString escaped = value;
    escaped.replace("\\", "\\\\");
    escaped.replace(":", "\\:");
    escaped.replace("'", "\\'");
    escaped.replace(",", "\\,");
    escaped.replace("[", "\\[");
    escaped.replace("]", "\\]");
    return escaped;
}
}

class TimelineWidget : public QWidget {
public:
    explicit TimelineWidget(QWidget *parent = nullptr) : QWidget(parent) {
        setMinimumHeight(230);
        setMouseTracking(true);
    }
    void setData(const QVector<Clip> &clips, const QVector<Marker> &markers,
                 int selected, double duration, int pixelsPerSecond) {
        m_clips = clips;
        m_markers = markers;
        m_selected = selected;
        m_duration = std::max(30.0, duration);
        m_pps = std::max(10, pixelsPerSecond);
        setMinimumWidth(92 + int(m_duration * m_pps));
        update();
    }
    std::function<void(int)> onSelect;
    std::function<void()> onStartMove;
    std::function<void(int, double)> onMove;
    std::function<void(double)> onSeek;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor("#101217"));
        const int labelW = 88;
        const int rulerH = 27;
        const int laneH = 31;
        const int pps = m_pps;
        p.fillRect(0, 0, width(), rulerH, QColor("#1d2027"));
        p.setPen(QColor("#7f8793"));
        const int major = std::max(5, (pps < 22 ? 10 : 5));
        for (int s = 0; s <= int(m_duration) + major; s += major) {
            const int x = labelW + s * pps;
            p.drawLine(x, rulerH - 5, x, height());
            p.drawText(x + 3, 18, formatTime(s));
        }
        for (int row = 0; row < TRACK_COUNT; ++row) {
            const int y = rulerH + row * laneH;
            p.fillRect(0, y, labelW, laneH - 1, QColor("#20242c"));
            p.fillRect(labelW, y, width() - labelW, laneH - 1,
                       row < 3 ? QColor("#151820") : QColor("#131a19"));
            p.setPen(QColor("#b6bbc4"));
            p.drawText(8, y + 20, TRACK_NAMES[row]);
            p.setPen(QColor("#292d36"));
            p.drawLine(labelW, y + laneH - 1, width(), y + laneH - 1);
        }
        for (int i = 0; i < m_clips.size(); ++i) {
            const Clip &c = m_clips[i];
            if (c.track < 0 || c.track >= TRACK_COUNT) continue;
            const int x = labelW + int(c.start * pps);
            const int y = rulerH + c.track * laneH + 4;
            const int w = std::max(34, int(c.contentLength() * pps));
            const QRect box(x, y, w, laneH - 8);
            QColor fill = c.isTitle ? QColor("#8d5cf6") :
                          c.track < 3 ? QColor("#276e9c") : QColor("#24846a");
            if (i == m_selected) fill = QColor("#d64f58");
            p.setPen(QPen(i == m_selected ? QColor("#ffd6d8") : fill.lighter(135), 1));
            p.setBrush(fill);
            p.drawRoundedRect(box, 5, 5);
            p.setPen(Qt::white);
            QString label = c.isTitle ? c.titleStyle.toUpper() + " · " + c.title : QFileInfo(c.path).fileName();
            p.drawText(box.adjusted(7, 0, -5, 0), Qt::AlignVCenter | Qt::TextSingleLine,
                       p.fontMetrics().elidedText(label, Qt::ElideRight, w - 12));
        }
        for (const Marker &m : m_markers) {
            const int x = labelW + int(m.time * pps);
            p.setPen(QPen(QColor("#ffd166"), 2));
            p.drawLine(x, rulerH, x, height());
            p.setBrush(QColor("#ffd166"));
            p.drawEllipse(QPoint(x, rulerH + 2), 4, 4);
        }
        if (m_playhead >= 0.0) {
            const int x = labelW + int(m_playhead * pps);
            p.setPen(QPen(QColor("#ff5c66"), 2));
            p.drawLine(x, rulerH, x, height());
        }
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton) return;
        const int labelW = 88, rulerH = 27, laneH = 31;
        const double time = std::max(0.0, double(e->pos().x() - labelW) / m_pps);
        int hit = -1;
        for (int i = m_clips.size() - 1; i >= 0; --i) {
            const Clip &c = m_clips[i];
            QRect r(labelW + int(c.start * m_pps), rulerH + c.track * laneH + 3,
                    std::max(34, int(c.contentLength() * m_pps)), laneH - 6);
            if (r.contains(e->pos())) { hit = i; break; }
        }
        if (hit >= 0) {
            m_drag = hit;
            m_dragOffset = time - m_clips[hit].start;
            if (onStartMove) onStartMove();
            if (onSelect) onSelect(hit);
        } else if (e->pos().x() > labelW && e->pos().y() > rulerH) {
            m_drag = -1;
            if (onSeek) onSeek(time);
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!(e->buttons() & Qt::LeftButton) || m_drag < 0) return;
        const double time = std::max(0.0, double(e->pos().x() - 88) / m_pps - m_dragOffset);
        if (onMove) onMove(m_drag, time);
    }
    void mouseReleaseEvent(QMouseEvent *) override { m_drag = -1; }
private:
    QVector<Clip> m_clips;
    QVector<Marker> m_markers;
    int m_selected = -1;
    int m_pps = 30;
    int m_drag = -1;
    double m_dragOffset = 0.0;
    double m_duration = 30.0;
    double m_playhead = -1.0;
public:
    void setPlayhead(double t) { m_playhead = t; update(); }
};

class CameraCaptureDialog : public QDialog {
public:
    explicit CameraCaptureDialog(QWidget *parent = nullptr) : QDialog(parent) {
        setWindowTitle("LUMA STUDIO · Captura con filtros");
        resize(1020, 700);
        setMinimumSize(840, 580);
        setStyleSheet(R"(
            QDialog,QWidget { background:#111318; color:#eef0f4; font-family:Arial; }
            QFrame#card { background:#1b1e25; border:1px solid #30343d; border-radius:10px; }
            QLabel#preview { background:#050608; color:#eef0f4; border-radius:8px; }
            QLabel#muted { color:#a0a5af; font-size:10px; }
            QPushButton { background:#292d35; border:1px solid #414650; border-radius:7px; padding:8px 10px; font-weight:bold; }
            QPushButton#red { background:#b93445; border:0; }
            QPushButton#green { background:#16835f; border:0; }
            QComboBox,QLineEdit { background:#11141a; border:1px solid #414650; border-radius:6px; padding:6px; }
            QSlider::groove:horizontal { height:5px; background:#383d47; border-radius:2px; }
            QSlider::handle:horizontal { background:#e04b58; width:13px; margin:-4px 0; border-radius:6px; }
        )");

        auto *root = new QVBoxLayout(this);
        auto *header = new QHBoxLayout();
        auto *name = new QLabel("CAPTURA EN VIVO"); name->setStyleSheet("font-size:18px;font-weight:bold;");
        m_status = new QLabel("● CÁMARA APAGADA"); m_status->setStyleSheet("background:#292d35;border-radius:7px;padding:8px 10px;font-weight:bold;");
        header->addWidget(name); header->addStretch(); header->addWidget(m_status); root->addLayout(header);

        auto *body = new QHBoxLayout();
        auto *monitor = new QFrame(); monitor->setObjectName("card");
        auto *monitorLayout = new QVBoxLayout(monitor); monitorLayout->setContentsMargins(10,10,10,10);
        m_preview = new QLabel("Elige una cámara y pulsa INICIAR CÁMARA");
        m_preview->setObjectName("preview"); m_preview->setAlignment(Qt::AlignCenter);
        m_preview->setMinimumSize(560,390); m_preview->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        monitorLayout->addWidget(m_preview,1);
        auto *saveRow = new QHBoxLayout();
        m_name = new QLineEdit(); m_name->setPlaceholderText("Nombre para la foto o el video");
        m_photoButton = new QPushButton("FOTO"); m_photoButton->setObjectName("green"); m_photoButton->setEnabled(false);
        m_recordButton = new QPushButton("●  GRABAR"); m_recordButton->setObjectName("red"); m_recordButton->setEnabled(false);
        saveRow->addWidget(m_name,1); saveRow->addWidget(m_photoButton); saveRow->addWidget(m_recordButton);
        monitorLayout->addLayout(saveRow); body->addWidget(monitor,1);

        auto *panel = new QFrame(); panel->setObjectName("card"); panel->setMinimumWidth(250); panel->setMaximumWidth(290);
        auto *controls = new QVBoxLayout(panel); controls->setContentsMargins(12,12,12,12); controls->setSpacing(7);
        controls->addWidget(fieldLabel("CÁMARA"));
        m_cameraCombo = new QComboBox();
        for (int i=0;i<5;++i) m_cameraCombo->addItem(i==0?"Integrada / cámara 0":QString("Cámara %1").arg(i),i);
        controls->addWidget(m_cameraCombo);
        m_cameraButton = new QPushButton("INICIAR CÁMARA"); controls->addWidget(m_cameraButton);
        controls->addWidget(fieldLabel("FILTRO EN VIVO"));
        m_filterCombo = new QComboBox();
        m_filterCombo->addItems({"Original","Blanco y negro","Sepia","Cálido","Frío","Negativo","Desenfoque","Nitidez","Caricatura","Bordes","Pixelado"});
        controls->addWidget(m_filterCombo);
        addSlider(controls,"Intensidad",m_intensity,0,100,100);
        addSlider(controls,"Brillo",m_brightness,-50,50,0);
        addSlider(controls,"Contraste",m_contrast,50,150,100);
        m_mirror = new QCheckBox("Vista espejo"); controls->addWidget(m_mirror);
        m_grid = new QCheckBox("Guía de tercios"); controls->addWidget(m_grid);
        m_detectFace = new QCheckBox("Detectar rostro"); m_detectFace->setChecked(true); controls->addWidget(m_detectFace);
        controls->addWidget(fieldLabel("MICRÓFONO PARA VIDEO"));
        m_microphoneCombo = new QComboBox();
        const auto microphones = QMediaDevices::audioInputs();
        for (const auto &mic : microphones) m_microphoneCombo->addItem(mic.description());
        if (microphones.isEmpty()) m_microphoneCombo->addItem("Sin micrófono disponible");
        controls->addWidget(m_microphoneCombo);
        m_audioMeter = new QProgressBar(); m_audioMeter->setRange(0,100); m_audioMeter->setTextVisible(false); controls->addWidget(m_audioMeter);
        auto *closeButton = new QPushButton("CERRAR"); controls->addWidget(closeButton); controls->addStretch(); body->addWidget(panel);
        root->addLayout(body,1);

        m_frameInput = new QVideoFrameInput(this);
        m_session.setVideoFrameInput(m_frameInput);
        m_session.setRecorder(&m_recorder);
        m_timer = new QTimer(this); m_timer->setTimerType(Qt::PreciseTimer); m_timer->setInterval(33);
        loadFaceDetector();

        QObject::connect(m_timer,&QTimer::timeout,this,[this](){ showFrame(); });
        QObject::connect(m_cameraButton,&QPushButton::clicked,this,[this](){
            if(m_camera.isOpened()) stopCamera(); else startCamera();
        });
        QObject::connect(m_recordButton,&QPushButton::clicked,this,[this](){
            if(m_recording) stopRecording(); else startRecording();
        });
        QObject::connect(m_photoButton,&QPushButton::clicked,this,[this](){ savePhoto(); });
        QObject::connect(closeButton,&QPushButton::clicked,this,[this](){ this->close(); });
        QObject::connect(&m_recorder,&QMediaRecorder::recorderStateChanged,this,[this](QMediaRecorder::RecorderState state){
            if(state==QMediaRecorder::StoppedState && m_stopPending) finishRecording();
        });
        QObject::connect(&m_recorder,&QMediaRecorder::errorOccurred,this,[this](QMediaRecorder::Error,const QString &message){
            m_stopPending=false; m_recording=false; m_recordButton->setText("●  GRABAR");
            QMessageBox::warning(this,"Grabación",message.isEmpty()?"No se pudo grabar el video.":message);
        });
    }

    ~CameraCaptureDialog() override {
        m_timer->stop();
        if(m_recording || m_stopPending) m_recorder.stop();
        stopMicrophone();
        m_camera.release();
    }

    std::function<void(const QString &)> onVideoSaved;
    std::function<void(const QString &)> onPhotoSaved;

private:
    QLabel *m_preview=nullptr, *m_status=nullptr;
    QLineEdit *m_name=nullptr;
    QComboBox *m_cameraCombo=nullptr, *m_filterCombo=nullptr, *m_microphoneCombo=nullptr;
    QPushButton *m_cameraButton=nullptr, *m_photoButton=nullptr, *m_recordButton=nullptr;
    QSlider *m_intensity=nullptr, *m_brightness=nullptr, *m_contrast=nullptr;
    QCheckBox *m_mirror=nullptr, *m_grid=nullptr, *m_detectFace=nullptr;
    QProgressBar *m_audioMeter=nullptr;
    QTimer *m_timer=nullptr;
    cv::VideoCapture m_camera;
    cv::CascadeClassifier m_faceDetector;
    bool m_faceReady=false, m_recording=false, m_stopPending=false;
    cv::Mat m_frame, m_filtered;
    QMediaCaptureSession m_session;
    QMediaRecorder m_recorder;
    QVideoFrameInput *m_frameInput=nullptr;
    QAudioBufferInput *m_audioInput=nullptr;
    QAudioSource *m_audioSource=nullptr;
    QIODevice *m_audioDevice=nullptr;
    QAudioFormat m_audioFormat;
    QQueue<QAudioBuffer> m_audioQueue;
    QElapsedTimer m_recordClock;
    qint64 m_audioUs=0;
    QString m_videoPath;

    QLabel *fieldLabel(const QString &text) {
        auto *label=new QLabel(text); label->setObjectName("muted"); return label;
    }
    void addSlider(QVBoxLayout *layout,const QString &label,QSlider *&slider,int min,int max,int value) {
        layout->addWidget(fieldLabel(label)); slider=new QSlider(Qt::Horizontal); slider->setRange(min,max); slider->setValue(value); layout->addWidget(slider);
    }
    QString safeName() const {
        QString n=m_name->text().trimmed(); if(n.isEmpty()) n="Luma";
        for(const QChar c:QString("/\\:*?\"<>|")) n.replace(c,'_');
        n.replace(' ','_'); return n;
    }
    void loadFaceDetector() {
        const QString prefix=qEnvironmentVariable("CONDA_PREFIX");
        if(!prefix.isEmpty()) m_faceReady=m_faceDetector.load((prefix+"/share/opencv4/haarcascades/haarcascade_frontalface_default.xml").toStdString());
        if(!m_faceReady) m_faceReady=m_faceDetector.load("/Users/angel/miniforge3/envs/visioncam/share/opencv4/haarcascades/haarcascade_frontalface_default.xml");
        if(m_detectFace) m_detectFace->setEnabled(m_faceReady);
        if(!m_faceReady && m_detectFace) m_detectFace->setChecked(false);
    }
    void startCamera() {
        const int index=m_cameraCombo->currentData().toInt();
        if(!m_camera.open(index,cv::CAP_AVFOUNDATION) && !m_camera.open(index)) {
            QMessageBox::warning(this,"Cámara","No pude abrir esa cámara. Revisa los permisos de cámara de macOS."); return;
        }
        m_camera.set(cv::CAP_PROP_FRAME_WIDTH,1280); m_camera.set(cv::CAP_PROP_FRAME_HEIGHT,720); m_camera.set(cv::CAP_PROP_FPS,30);
        m_cameraButton->setText("DETENER CÁMARA"); m_recordButton->setEnabled(true); m_photoButton->setEnabled(true);
        m_status->setText("● CÁMARA ACTIVA"); m_timer->start(); startMicrophone();
    }
    void stopCamera() {
        if(m_recording) stopRecording();
        m_timer->stop(); stopMicrophone(); m_camera.release(); m_frame.release(); m_filtered.release();
        m_cameraButton->setText("INICIAR CÁMARA"); m_recordButton->setEnabled(false); m_photoButton->setEnabled(false);
        m_status->setText("● CÁMARA APAGADA"); m_preview->setPixmap(QPixmap()); m_preview->setText("Cámara detenida"); m_audioMeter->setValue(0);
    }
    void startMicrophone() {
        const auto devices=QMediaDevices::audioInputs(); const int i=m_microphoneCombo->currentIndex();
        if(devices.isEmpty() || i<0 || i>=devices.size()) return;
        m_audioFormat=devices[i].preferredFormat();
        m_audioInput=new QAudioBufferInput(m_audioFormat,this); m_session.setAudioBufferInput(m_audioInput);
        m_audioSource=new QAudioSource(devices[i],m_audioFormat,this); m_audioDevice=m_audioSource->start();
        if(!m_audioDevice) { m_audioMeter->setValue(0); return; }
        QObject::connect(m_audioInput,&QAudioBufferInput::readyToSendAudioBuffer,this,[this](){ sendAudioQueue(); });
        QObject::connect(m_audioDevice,&QIODevice::readyRead,this,[this](){
            if(!m_audioDevice) return;
            const QByteArray bytes=m_audioDevice->readAll(); meterAudio(bytes);
            if(!m_recording || !m_audioInput || bytes.isEmpty()) return;
            QAudioBuffer buffer(bytes,m_audioFormat,m_audioUs);
            if(buffer.isValid()) { m_audioUs+=buffer.duration(); m_audioQueue.enqueue(buffer); sendAudioQueue(); }
        });
    }
    void stopMicrophone() {
        if(m_audioSource) { m_audioSource->stop(); m_audioSource->deleteLater(); m_audioSource=nullptr; }
        m_audioDevice=nullptr; m_audioQueue.clear();
        if(m_audioInput) { m_session.setAudioBufferInput(nullptr); m_audioInput->deleteLater(); m_audioInput=nullptr; }
    }
    void sendAudioQueue() {
        if(!m_audioInput) return;
        while(!m_audioQueue.isEmpty()) {
            if(!m_audioInput->sendAudioBuffer(m_audioQueue.head())) break;
            m_audioQueue.dequeue();
        }
    }
    void meterAudio(const QByteArray &bytes) {
        double peak=0.0;
        if(m_audioFormat.sampleFormat()==QAudioFormat::Int16) {
            const auto *samples=reinterpret_cast<const qint16*>(bytes.constData());
            const qsizetype count=bytes.size()/qsizetype(sizeof(qint16));
            for(qsizetype i=0;i<count;++i) peak=std::max(peak,std::abs(double(samples[i])/32768.0));
        } else if(m_audioFormat.sampleFormat()==QAudioFormat::Float) {
            const auto *samples=reinterpret_cast<const float*>(bytes.constData());
            const qsizetype count=bytes.size()/qsizetype(sizeof(float));
            for(qsizetype i=0;i<count;++i) peak=std::max(peak,std::abs(double(samples[i])));
        }
        m_audioMeter->setValue(int(std::min(1.0,peak)*100));
    }
    cv::Mat applyFilter(const cv::Mat &input) {
        const QString mode=m_filterCombo->currentText(); cv::Mat effect,gray;
        if(mode=="Blanco y negro") { cv::cvtColor(input,gray,cv::COLOR_BGR2GRAY); cv::cvtColor(gray,effect,cv::COLOR_GRAY2BGR); }
        else if(mode=="Sepia" || mode=="Cálido") {
            const cv::Matx<float,3,3> sepia(.131f,.534f,.272f,.168f,.686f,.349f,.189f,.769f,.393f);
            cv::transform(input,effect,sepia); if(mode=="Cálido") cv::add(effect,cv::Scalar(0,5,18),effect);
        } else if(mode=="Frío") { effect=input.clone(); cv::add(effect,cv::Scalar(20,4,0),effect); }
        else if(mode=="Negativo") cv::bitwise_not(input,effect);
        else if(mode=="Desenfoque") cv::GaussianBlur(input,effect,cv::Size(19,19),0);
        else if(mode=="Nitidez") { const cv::Matx<float,3,3> k(0,-1,0,-1,5,-1,0,-1,0); cv::filter2D(input,effect,-1,k); }
        else if(mode=="Bordes") { cv::cvtColor(input,gray,cv::COLOR_BGR2GRAY); cv::Canny(gray,gray,70,140); cv::cvtColor(gray,effect,cv::COLOR_GRAY2BGR); }
        else if(mode=="Pixelado") { cv::Mat small; cv::resize(input,small,cv::Size(),.08,.08); cv::resize(small,effect,input.size(),0,0,cv::INTER_NEAREST); }
        else if(mode=="Caricatura") {
            cv::Mat smooth,edges,edgeColor; cv::bilateralFilter(input,smooth,9,75,75); cv::cvtColor(input,gray,cv::COLOR_BGR2GRAY); cv::medianBlur(gray,gray,7);
            cv::adaptiveThreshold(gray,edges,255,cv::ADAPTIVE_THRESH_MEAN_C,cv::THRESH_BINARY,9,9); cv::cvtColor(edges,edgeColor,cv::COLOR_GRAY2BGR); cv::bitwise_and(smooth,edgeColor,effect);
        } else return input.clone();
        cv::Mat result; const double amount=m_intensity->value()/100.0; cv::addWeighted(effect,amount,input,1.0-amount,0,result); return result;
    }
    void showFrame() {
        m_camera >> m_frame; if(m_frame.empty()) return;
        if(m_mirror->isChecked()) cv::flip(m_frame,m_frame,1);
        m_filtered=applyFilter(m_frame);
        m_filtered.convertTo(m_filtered,-1,m_contrast->value()/100.0,m_brightness->value());
        if(m_faceReady && m_detectFace->isChecked()) {
            cv::Mat gray; std::vector<cv::Rect> faces; cv::cvtColor(m_frame,gray,cv::COLOR_BGR2GRAY); cv::equalizeHist(gray,gray);
            m_faceDetector.detectMultiScale(gray,faces,1.1,5,0,cv::Size(60,60));
            for(const auto &face:faces) cv::rectangle(m_filtered,face,cv::Scalar(70,220,120),2);
        }
        if(m_grid->isChecked()) {
            cv::line(m_filtered,{m_filtered.cols/3,0},{m_filtered.cols/3,m_filtered.rows},cv::Scalar(230,230,230),1);
            cv::line(m_filtered,{2*m_filtered.cols/3,0},{2*m_filtered.cols/3,m_filtered.rows},cv::Scalar(230,230,230),1);
            cv::line(m_filtered,{0,m_filtered.rows/3},{m_filtered.cols,m_filtered.rows/3},cv::Scalar(230,230,230),1);
            cv::line(m_filtered,{0,2*m_filtered.rows/3},{m_filtered.cols,2*m_filtered.rows/3},cv::Scalar(230,230,230),1);
        }
        if(m_recording && m_frameInput) {
            QImage source(m_filtered.data,m_filtered.cols,m_filtered.rows,int(m_filtered.step),QImage::Format_BGR888);
            QVideoFrame frame(source.copy().convertToFormat(QImage::Format_ARGB32));
            const qint64 time=m_recordClock.elapsed()*1000; frame.setStartTime(time); frame.setEndTime(time+33333); m_frameInput->sendVideoFrame(frame);
        }
        QImage image(m_filtered.data,m_filtered.cols,m_filtered.rows,int(m_filtered.step),QImage::Format_BGR888);
        m_preview->setPixmap(QPixmap::fromImage(image.copy()).scaled(m_preview->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));
    }
    void startRecording() {
        if(!m_camera.isOpened() || m_filtered.empty()) { QMessageBox::information(this,"Grabar","Inicia la cámara primero."); return; }
        const QString folder=QDir::homePath()+"/Movies/LumaStudio"; QDir().mkpath(folder);
        m_videoPath=folder+"/"+safeName()+"_"+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss")+".mp4";
        QMediaFormat format; format.setFileFormat(QMediaFormat::MPEG4); format.setVideoCodec(QMediaFormat::VideoCodec::H264); format.setAudioCodec(QMediaFormat::AudioCodec::AAC);
        m_recorder.setMediaFormat(format); m_recorder.setQuality(QMediaRecorder::HighQuality); m_recorder.setVideoFrameRate(30); m_recorder.setOutputLocation(QUrl::fromLocalFile(m_videoPath));
        m_audioQueue.clear(); m_audioUs=0; m_recordClock.start(); m_recording=true; m_recorder.record();
        m_recordButton->setText("■ DETENER Y GUARDAR"); m_status->setText("● GRABANDO VIDEO CON FILTRO");
    }
    void stopRecording() {
        if(!m_recording) return;
        m_recording=false; m_stopPending=true; m_recorder.stop(); m_recordButton->setEnabled(false); m_status->setText("● FINALIZANDO VIDEO…");
    }
    void finishRecording() {
        if(!m_stopPending) return;
        m_stopPending=false; m_recordButton->setEnabled(true); m_recordButton->setText("●  GRABAR");
        if(QFileInfo::exists(m_videoPath) && QFileInfo(m_videoPath).size()>0) {
            m_status->setText("● VIDEO GUARDADO · AÑADIDO A LUMA");
            if(onVideoSaved) onVideoSaved(m_videoPath);
            QMessageBox::information(this,"Video guardado","El video se agregó a la biblioteca de LUMA STUDIO:\n"+m_videoPath);
        } else { m_status->setText("● NO SE GENERÓ EL VIDEO"); QMessageBox::warning(this,"Grabación","No encontré el archivo grabado. Revisa el mensaje de error de Qt Multimedia."); }
    }
    void savePhoto() {
        if(m_filtered.empty()) return;
        const QString folder=QDir::homePath()+"/Pictures/LumaStudio"; QDir().mkpath(folder);
        const QString path=folder+"/"+safeName()+"_"+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss")+".jpg";
        if(cv::imwrite(path.toStdString(),m_filtered)) { m_status->setText("● FOTO GUARDADA"); if(onPhotoSaved) onPhotoSaved(path); QMessageBox::information(this,"Foto guardada","Foto guardada en:\n"+path); }
        else QMessageBox::warning(this,"Foto","No pude guardar la foto.");
    }
};

class VideoEditor : public QMainWindow {
public:
    VideoEditor() {
        setWindowTitle("LUMA STUDIO · Editor de video");
        resize(1420, 900);
        setMinimumSize(1120, 740);
        setStyleSheet(R"(
            QWidget { background:#111318; color:#eef0f4; font-family:Arial; font-size:12px; }
            QFrame#card { background:#1b1e25; border:1px solid #30343d; border-radius:10px; }
            QLabel#brand { font-size:22px; font-weight:800; letter-spacing:1px; }
            QLabel#muted { color:#a0a5af; font-size:10px; }
            QLabel#status { background:#292d35; border-radius:7px; padding:8px 12px; font-weight:bold; }
            QPushButton { background:#292d35; border:1px solid #414650; border-radius:7px; padding:8px 10px; font-weight:bold; }
            QPushButton:hover { background:#3a404b; }
            QPushButton#primary { background:#b93445; border:0; }
            QPushButton#green { background:#16835f; border:0; }
            QComboBox,QSpinBox,QDoubleSpinBox,QLineEdit,QTextEdit { background:#11141a; border:1px solid #414650; border-radius:6px; padding:5px; }
            QComboBox QAbstractItemView { background:#20242c; selection-background-color:#b93445; }
            QListWidget { background:#11141a; border:1px solid #333944; border-radius:6px; }
            QSlider::groove:horizontal { height:5px; background:#383d47; border-radius:2px; }
            QSlider::handle:horizontal { background:#e04b58; width:13px; margin:-4px 0; border-radius:6px; }
            QProgressBar { background:#292d35; border:0; border-radius:4px; height:9px; }
            QProgressBar::chunk { background:#28c780; border-radius:4px; }
            QScrollArea { border:0; background:transparent; }
        )");

        buildInterface();
        m_ffmpeg = ffmpegExecutable("ffmpeg");
        m_ffprobe = ffmpegExecutable("ffprobe");
        if (m_ffmpeg.isEmpty() || m_ffprobe.isEmpty()) {
            status->setText("● FALTA FFmpeg");
            QTimer::singleShot(500, this, [this]() { showFfmpegHelp(); });
        } else {
            status->setText("● EDITOR LISTO · FFmpeg conectado");
        }
    }

private:
    QListWidget *mediaBin = nullptr;
    QVideoWidget *preview = nullptr;
    QLabel *status = nullptr;
    QLabel *positionLabel = nullptr;
    QLabel *selectedLabel = nullptr;
    QMediaPlayer *player = nullptr;
    QAudioOutput *audioOutput = nullptr;
    QSlider *seekSlider = nullptr;
    QSlider *zoomSlider = nullptr;
    QComboBox *trackCombo = nullptr;
    QComboBox *transitionCombo = nullptr;
    QComboBox *filterCombo = nullptr;
    QComboBox *audioEffectCombo = nullptr;
    QComboBox *rotationCombo = nullptr;
    QComboBox *presetCombo = nullptr;
    QComboBox *qualityCombo = nullptr;
    QDoubleSpinBox *inSpin = nullptr, *outSpin = nullptr, *startSpin = nullptr;
    QDoubleSpinBox *speedSpin = nullptr, *volumeInSpin = nullptr, *volumeOutSpin = nullptr;
    QDoubleSpinBox *audioFadeInSpin = nullptr, *audioFadeOutSpin = nullptr;
    QDoubleSpinBox *zoomInSpin = nullptr, *zoomOutSpin = nullptr;
    QDoubleSpinBox *xInSpin = nullptr, *xOutSpin = nullptr, *yInSpin = nullptr, *yOutSpin = nullptr;
    QDoubleSpinBox *freezeSpin = nullptr;
    QSpinBox *brightnessSpin = nullptr, *contrastSpin = nullptr, *saturationSpin = nullptr;
    QCheckBox *chromaCheck = nullptr, *stabilizeCheck = nullptr, *freezeCheck = nullptr;
    QProgressBar *exportProgress = nullptr;
    QPushButton *exportButton = nullptr, *cancelButton = nullptr;
    TimelineWidget *timeline = nullptr;
    QScrollArea *timelineScroll = nullptr;

    QVector<Clip> clips;
    QVector<Marker> markers;
    QHash<QString, MediaInfo> mediaCache;
    int selectedClip = -1;
    double projectDuration = 0.0;
    QString projectPath;
    QString m_ffmpeg, m_ffprobe;
    QProcess *exportProcess = nullptr;
    std::unique_ptr<QTemporaryDir> exportTemp;
    bool cancelRequested = false;
    QVector<QJsonObject> undoStack, redoStack;
    bool updatingControls = false;

    void buildInterface() {
        auto *central = new QWidget;
        auto *root = new QVBoxLayout(central);
        root->setContentsMargins(14, 12, 14, 12);
        root->setSpacing(9);

        auto *header = new QHBoxLayout;
        auto *brandCol = new QVBoxLayout;
        auto *brand = new QLabel("LUMA STUDIO  ·  VIDEO EDITOR");
        brand->setObjectName("brand");
        auto *sub = new QLabel("PROYECTO MULTIPISTA  /  PROCESAMIENTO CON FFMPEG");
        sub->setObjectName("muted");
        brandCol->addWidget(brand); brandCol->addWidget(sub);
        header->addLayout(brandCol); header->addStretch();
        status = new QLabel("● INICIANDO"); status->setObjectName("status");
        header->addWidget(status);
        root->addLayout(header);

        auto *toolbar = new QHBoxLayout;
        addButton(toolbar, "＋ Importar medios", [this]() { importMedia(); });
        addButton(toolbar, "＋ Música / audio", [this]() { importAudio(); });
        addButton(toolbar, "＋ Título", [this]() { addTitle(); });
        addButton(toolbar, "＋ Subtítulo", [this]() { addSubtitle(); });
        addButton(toolbar, "＋ Subtítulos SRT", [this]() { importSrt(); });
        addButton(toolbar, "＋ Marca de agua", [this]() { addWatermark(); });
        addButton(toolbar, "Guardar proyecto", [this]() { saveProject(); });
        addButton(toolbar, "Abrir proyecto", [this]() { openProject(); });
        toolbar->addStretch();
        exportButton = addButton(toolbar, "EXPORTAR VIDEO", [this]() { exportVideo(); }, "primary");
        cancelButton = addButton(toolbar, "Cancelar", [this]() { cancelExport(); });
        cancelButton->setEnabled(false);
        root->addLayout(toolbar);

        auto *splitter = new QSplitter(Qt::Horizontal);
        splitter->setChildrenCollapsible(false);
        splitter->addWidget(buildMediaPanel());
        splitter->addWidget(buildCenterPanel());
        splitter->addWidget(buildInspectorPanel());
        splitter->setStretchFactor(0, 0); splitter->setStretchFactor(1, 1); splitter->setStretchFactor(2, 0);
        splitter->setSizes({220, 880, 280});
        root->addWidget(splitter, 1);

        auto *progressRow = new QHBoxLayout;
        positionLabel = new QLabel("00:00:00");
        exportProgress = new QProgressBar; exportProgress->setRange(0, 100); exportProgress->setValue(0);
        progressRow->addWidget(new QLabel("EXPORTACIÓN")); progressRow->addWidget(exportProgress, 1);
        root->addLayout(progressRow);
        setCentralWidget(central);
        setupPlayer();
        setupTimelineCallbacks();
        installShortcuts();
        refreshTimeline();
    }

    QWidget *buildMediaPanel() {
        auto *panel = new QFrame; panel->setObjectName("card");
        auto *layout = new QVBoxLayout(panel); layout->setContentsMargins(10, 10, 10, 10);
        auto *h = new QLabel("BIBLIOTECA DE MEDIOS"); h->setObjectName("muted"); layout->addWidget(h);
        auto *capture = new QPushButton("● Capturar con cámara"); capture->setObjectName("green"); layout->addWidget(capture);
        QObject::connect(capture,&QPushButton::clicked,this,[this](){ openCameraCapture(); });
        mediaBin = new QListWidget; mediaBin->setMinimumWidth(190); layout->addWidget(mediaBin, 1);
        auto *add = new QPushButton("Añadir selección a pista"); layout->addWidget(add);
        QObject::connect(add, &QPushButton::clicked, this, [this]() { addSelectedMedia(); });
        QObject::connect(mediaBin, &QListWidget::itemDoubleClicked, this,
                         [this](QListWidgetItem *item) { previewPath(item->data(Qt::UserRole).toString()); });
        auto *hint = new QLabel("Doble clic para previsualizar. Importa videos, música o narraciones.");
        hint->setObjectName("muted"); hint->setWordWrap(true); layout->addWidget(hint);
        return panel;
    }

    QWidget *buildCenterPanel() {
        auto *panel = new QWidget;
        auto *layout = new QVBoxLayout(panel); layout->setContentsMargins(0, 0, 0, 0); layout->setSpacing(8);
        auto *previewCard = new QFrame; previewCard->setObjectName("card");
        auto *pv = new QVBoxLayout(previewCard); pv->setContentsMargins(9, 9, 9, 9);
        preview = new QVideoWidget; preview->setMinimumSize(480, 300); preview->setStyleSheet("background:#050608;");
        pv->addWidget(preview, 1);
        auto *transport = new QHBoxLayout;
        auto *play = new QPushButton("▶ / ❚❚");
        auto *stop = new QPushButton("■");
        seekSlider = new QSlider(Qt::Horizontal); seekSlider->setRange(0, 1000);
        positionLabel = new QLabel("00:00:00");
        transport->addWidget(play); transport->addWidget(stop); transport->addWidget(seekSlider, 1); transport->addWidget(positionLabel);
        pv->addLayout(transport); layout->addWidget(previewCard, 1);
        QObject::connect(play, &QPushButton::clicked, this, [this]() {
            if (player->playbackState() == QMediaPlayer::PlayingState) player->pause(); else player->play();
        });
        QObject::connect(stop, &QPushButton::clicked, this, [this]() { player->stop(); });
        QObject::connect(seekSlider, &QSlider::sliderMoved, this, [this](int v) {
            player->setPosition(qint64(v) * player->duration() / 1000);
        });

        auto *timelineCard = new QFrame; timelineCard->setObjectName("card");
        auto *tl = new QVBoxLayout(timelineCard); tl->setContentsMargins(9, 8, 9, 8); tl->setSpacing(6);
        auto *tools = new QHBoxLayout;
        addButton(tools, "Dividir", [this]() { splitSelected(); });
        addButton(tools, "Eliminar", [this]() { removeSelected(); });
        addButton(tools, "↑", [this]() { moveSelected(-1); });
        addButton(tools, "↓", [this]() { moveSelected(1); });
        addButton(tools, "＋ Marcador", [this]() { addMarker(); });
        addButton(tools, "Deshacer", [this]() { undo(); });
        addButton(tools, "Rehacer", [this]() { redo(); });
        tools->addStretch();
        auto *zlabel = new QLabel("Zoom"); tools->addWidget(zlabel);
        zoomSlider = new QSlider(Qt::Horizontal); zoomSlider->setRange(10, 80); zoomSlider->setValue(28); zoomSlider->setFixedWidth(100); tools->addWidget(zoomSlider);
        tl->addLayout(tools);
        timelineScroll = new QScrollArea; timelineScroll->setWidgetResizable(false); timelineScroll->setMinimumHeight(210);
        timeline = new TimelineWidget; timelineScroll->setWidget(timeline); tl->addWidget(timelineScroll, 1);
        layout->addWidget(timelineCard, 0);
        QObject::connect(zoomSlider, &QSlider::valueChanged, this, [this]() { refreshTimeline(); });
        return panel;
    }

    QWidget *buildInspectorPanel() {
        auto *scroll = new QScrollArea; scroll->setWidgetResizable(true); scroll->setMinimumWidth(270); scroll->setMaximumWidth(310);
        auto *panel = new QFrame; panel->setObjectName("card");
        auto *layout = new QVBoxLayout(panel); layout->setContentsMargins(11, 10, 11, 10); layout->setSpacing(6);
        auto *title = new QLabel("INSPECTOR DE CLIP"); title->setObjectName("muted"); layout->addWidget(title);
        selectedLabel = new QLabel("Selecciona un clip de la línea de tiempo"); selectedLabel->setWordWrap(true); layout->addWidget(selectedLabel);
        trackCombo = new QComboBox; for (int i = 0; i < TRACK_COUNT; ++i) trackCombo->addItem(TRACK_NAMES[i], i);
        addField(layout, "Pista", trackCombo);
        inSpin = doubleSpin(0, 9999, 0.1); outSpin = doubleSpin(0, 9999, 0.1); startSpin = doubleSpin(0, 9999, 0.1);
        addField(layout, "Entrada de origen (s)", inSpin); addField(layout, "Salida de origen (s)", outSpin); addField(layout, "Inicio en línea de tiempo (s)", startSpin);
        speedSpin = doubleSpin(0.25, 2.0, 0.05); speedSpin->setValue(1.0); addField(layout, "Velocidad (0.25×–2×)", speedSpin);
        transitionCombo = new QComboBox; transitionCombo->addItems({"Corte", "Fundido", "Disolución", "Barrido"}); addField(layout, "Transición de entrada", transitionCombo);
        filterCombo = new QComboBox; filterCombo->addItems({"Original", "Blanco y negro", "Sepia", "Cálido", "Frío", "Negativo", "Desenfoque", "Nitidez", "Bordes", "Pixelado"}); addField(layout, "Filtro", filterCombo);
        audioEffectCombo = new QComboBox; audioEffectCombo->addItems({"Original", "Voz clara", "Compresión", "Reducción de ruido", "Eco"}); addField(layout, "Efecto de audio", audioEffectCombo);
        brightnessSpin = new QSpinBox; brightnessSpin->setRange(-100, 100); addField(layout, "Brillo", brightnessSpin);
        contrastSpin = new QSpinBox; contrastSpin->setRange(0, 200); contrastSpin->setValue(100); addField(layout, "Contraste (%)", contrastSpin);
        saturationSpin = new QSpinBox; saturationSpin->setRange(0, 200); saturationSpin->setValue(100); addField(layout, "Saturación (%)", saturationSpin);
        rotationCombo = new QComboBox; rotationCombo->addItems({"0°", "90° horario", "180°", "90° antihorario"}); addField(layout, "Rotación", rotationCombo);
        chromaCheck = new QCheckBox("Pantalla verde (chroma key)"); layout->addWidget(chromaCheck);
        stabilizeCheck = new QCheckBox("Estabilizar (deshake)"); layout->addWidget(stabilizeCheck);
        freezeCheck = new QCheckBox("Congelar último fotograma"); layout->addWidget(freezeCheck);
        freezeSpin = doubleSpin(0, 30, 0.5); freezeSpin->setValue(2); addField(layout, "Duración del congelado (s)", freezeSpin);
        auto *keyTitle = new QLabel("FOTOGRAMAS CLAVE · INICIO / FINAL"); keyTitle->setObjectName("muted"); layout->addWidget(keyTitle);
        zoomInSpin = doubleSpin(0.5, 3.0, 0.05); zoomInSpin->setValue(1.0); zoomOutSpin = doubleSpin(0.5, 3.0, 0.05); zoomOutSpin->setValue(1.0);
        addField(layout, "Zoom inicio", zoomInSpin); addField(layout, "Zoom final", zoomOutSpin);
        xInSpin = doubleSpin(-1, 1, 0.05); xOutSpin = doubleSpin(-1, 1, 0.05); yInSpin = doubleSpin(-1, 1, 0.05); yOutSpin = doubleSpin(-1, 1, 0.05);
        addField(layout, "Posición X inicio / final", pairWidget(xInSpin, xOutSpin));
        addField(layout, "Posición Y inicio / final", pairWidget(yInSpin, yOutSpin));
        volumeInSpin = doubleSpin(0, 3, 0.05); volumeInSpin->setValue(1); volumeOutSpin = doubleSpin(0, 3, 0.05); volumeOutSpin->setValue(1);
        addField(layout, "Volumen inicio / final", pairWidget(volumeInSpin, volumeOutSpin));
        audioFadeInSpin = doubleSpin(0, 10, 0.05); audioFadeOutSpin = doubleSpin(0, 10, 0.05);
        audioFadeInSpin->setValue(0.15); audioFadeOutSpin->setValue(0.15);
        addField(layout, "Fundido de audio · entrada / salida", pairWidget(audioFadeInSpin, audioFadeOutSpin));
        auto *apply = new QPushButton("APLICAR CAMBIOS AL CLIP"); apply->setObjectName("green"); layout->addWidget(apply);
        QObject::connect(apply, &QPushButton::clicked, this, [this]() { applyProperties(); });

        auto *presetTitle = new QLabel("EXPORTACIÓN"); presetTitle->setObjectName("muted"); layout->addWidget(presetTitle);
        presetCombo = new QComboBox; presetCombo->addItem("YouTube · 1080p horizontal", "1920x1080:30");
        presetCombo->addItem("HD · 720p horizontal", "1280x720:30");
        presetCombo->addItem("Reels / TikTok · vertical", "1080x1920:30");
        presetCombo->addItem("Cuadrado · redes", "1080x1080:30");
        presetCombo->addItem("Cine · 4K horizontal", "3840x2160:30");
        layout->addWidget(presetCombo);
        qualityCombo = new QComboBox; qualityCombo->addItems({"Alta calidad", "Equilibrado", "Archivo ligero"}); layout->addWidget(qualityCombo);
        scroll->setWidget(panel);
        return scroll;
    }

    void setupPlayer() {
        player = new QMediaPlayer(this); audioOutput = new QAudioOutput(this);
        player->setAudioOutput(audioOutput); player->setVideoOutput(preview);
        QObject::connect(player, &QMediaPlayer::positionChanged, this, [this](qint64 p) {
            const qint64 d = std::max<qint64>(1, player->duration());
            if (!seekSlider->isSliderDown()) seekSlider->setValue(int(p * 1000 / d));
            const double seconds = double(p) / 1000.0;
            positionLabel->setText(formatTime(seconds));
            if (selectedClip >= 0 && selectedClip < clips.size()) {
                const Clip &c = clips[selectedClip];
                timeline->setPlayhead(c.start + std::max(0.0, seconds - c.sourceIn) / c.speed);
            }
        });
        QObject::connect(player, &QMediaPlayer::errorOccurred, this,
                         [this](QMediaPlayer::Error, const QString &message) {
            status->setText("● NO SE PUDO PREVISUALIZAR");
            if (!message.isEmpty()) status->setToolTip(message);
        });
    }

    void setupTimelineCallbacks() {
        timeline->onSelect = [this](int i) { selectClip(i); };
        timeline->onStartMove = [this]() { pushUndo(); };
        timeline->onMove = [this](int i, double t) {
            if (i < 0 || i >= clips.size()) return;
            clips[i].start = t; refreshTimeline();
        };
        timeline->onSeek = [this](double t) {
            for (int i = clips.size() - 1; i >= 0; --i) {
                const Clip &c = clips[i];
                if (c.track < 3 && t >= c.start && t <= c.end() && !c.isTitle) {
                    selectClip(i); player->setPosition(qint64((c.sourceIn + (t - c.start) * c.speed) * 1000)); break;
                }
            }
        };
    }

    void installShortcuts() {
        auto bind = [this](const QKeySequence &key, std::function<void()> fn) {
            auto *action = new QAction(this); action->setShortcut(key); action->setShortcutContext(Qt::WindowShortcut); addAction(action);
            QObject::connect(action, &QAction::triggered, this, [fn]() { fn(); });
        };
        bind(QKeySequence::Undo, [this]() { undo(); });
        bind(QKeySequence::Redo, [this]() { redo(); });
        bind(QKeySequence::Save, [this]() { saveProject(); });
        bind(QKeySequence(Qt::Key_Space), [this]() { if (player->playbackState()==QMediaPlayer::PlayingState) player->pause(); else player->play(); });
        bind(QKeySequence(Qt::Key_Delete), [this]() { removeSelected(); });
    }

    QPushButton *addButton(QHBoxLayout *layout, const QString &text,
                           std::function<void()> callback, const QString &objectName = {}) {
        auto *button = new QPushButton(text); if (!objectName.isEmpty()) button->setObjectName(objectName);
        layout->addWidget(button); QObject::connect(button, &QPushButton::clicked, this, callback); return button;
    }
    void addField(QVBoxLayout *layout, const QString &label, QWidget *control) {
        auto *l = new QLabel(label); l->setObjectName("muted"); layout->addWidget(l); layout->addWidget(control);
    }
    QDoubleSpinBox *doubleSpin(double lo, double hi, double step) {
        auto *s = new QDoubleSpinBox; s->setRange(lo, hi); s->setSingleStep(step); s->setDecimals(2); s->setKeyboardTracking(false); return s;
    }
    QWidget *pairWidget(QWidget *a, QWidget *b) {
        auto *w = new QWidget; auto *h = new QHBoxLayout(w); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(4); h->addWidget(a); h->addWidget(b); return w;
    }

    MediaInfo probe(const QString &path) {
        if (mediaCache.contains(path)) return mediaCache.value(path);
        MediaInfo info;
        if (m_ffprobe.isEmpty()) { m_ffprobe = ffmpegExecutable("ffprobe"); }
        if (m_ffprobe.isEmpty()) return info;
        QProcess p; p.start(m_ffprobe, {"-v", "error", "-show_entries", "format=duration:stream=codec_type,width,height", "-of", "json", path});
        if (!p.waitForFinished(10000) || p.exitCode() != 0) return info;
        const QJsonDocument doc = QJsonDocument::fromJson(p.readAllStandardOutput());
        const QJsonObject root = doc.object();
        info.duration = root.value("format").toObject().value("duration").toVariant().toDouble();
        for (const QJsonValue &v : root.value("streams").toArray()) {
            const QJsonObject s = v.toObject();
            const QString type = s.value("codec_type").toString();
            if (type == "video") { info.video = true; info.width = s.value("width").toInt(); info.height = s.value("height").toInt(); }
            if (type == "audio") info.audio = true;
        }
        mediaCache.insert(path, info);
        return info;
    }

    void importMedia() {
        const QStringList files = QFileDialog::getOpenFileNames(this, "Importar medios", QDir::homePath(),
            "Videos y audio (*.mp4 *.mov *.m4v *.mkv *.avi *.webm *.mp3 *.wav *.m4a *.aac *.flac);;Todos los archivos (*)");
        addMediaFiles(files);
    }
    void openCameraCapture() {
        CameraCaptureDialog dialog(this);
        dialog.onVideoSaved = [this](const QString &path) {
            addMediaFiles({path});
            if(mediaBin->count()>0) {
                mediaBin->setCurrentRow(mediaBin->count()-1);
                const int v1=trackCombo->findData(0); if(v1>=0) trackCombo->setCurrentIndex(v1);
                addSelectedMedia();
            }
        };
        dialog.exec();
    }
    void importAudio() {
        const QStringList files = QFileDialog::getOpenFileNames(this, "Añadir música o narración", QDir::homePath(),
            "Audio (*.mp3 *.wav *.m4a *.aac *.flac *.ogg);;Todos los archivos (*)");
        addMediaFiles(files);
        if (!files.isEmpty()) trackCombo->setCurrentIndex(3);
    }
    void addMediaFiles(const QStringList &files) {
        for (const QString &path : files) {
            bool exists = false;
            for (int i = 0; i < mediaBin->count(); ++i) if (mediaBin->item(i)->data(Qt::UserRole).toString() == path) exists = true;
            if (exists) continue;
            const MediaInfo info = probe(path);
            if (!info.video && !info.audio) { QMessageBox::warning(this, "Archivo no compatible", "FFprobe no pudo leer:\n" + path); continue; }
            QIcon icon;
            if (info.video) {
                const QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/LumaStudio";
                QDir().mkpath(cacheDir);
                const QString key = QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Md5).toHex());
                const QString thumb = cacheDir + "/" + key + ".jpg";
                if (!QFileInfo::exists(thumb) && !m_ffmpeg.isEmpty()) {
                    QProcess p; p.start(m_ffmpeg, {"-y", "-v", "error", "-ss", "0.5", "-i", path, "-frames:v", "1", "-vf", "scale=140:80:force_original_aspect_ratio=decrease", thumb});
                    p.waitForFinished(5000);
                }
                if (QFileInfo::exists(thumb)) icon = QIcon(thumb);
            }
            auto *item = new QListWidgetItem(icon, QString("%1  ·  %2  ·  %3")
                .arg(info.video ? "VIDEO" : "AUDIO").arg(QFileInfo(path).fileName()).arg(formatTime(info.duration)));
            item->setData(Qt::UserRole, path); item->setToolTip(path); mediaBin->addItem(item);
        }
        if (!m_ffmpeg.isEmpty()) status->setText("● MEDIOS LISTOS · " + QString::number(mediaBin->count()) + " archivos");
    }
    void previewPath(const QString &path) {
        if (path.isEmpty()) return;
        player->setSource(QUrl::fromLocalFile(path)); player->play();
    }
    void addSelectedMedia() {
        auto *item = mediaBin->currentItem();
        if (!item) { QMessageBox::information(this, "Línea de tiempo", "Selecciona primero un video o audio de la biblioteca."); return; }
        const QString path = item->data(Qt::UserRole).toString();
        const MediaInfo info = probe(path);
        int track = trackCombo->currentData().toInt();
        if (track < 3 && !info.video) { QMessageBox::information(this, "Pista de video", "Ese archivo es solo audio. Elige una pista A1, A2 o A3."); return; }
        if (track >= 3 && !info.audio) { QMessageBox::information(this, "Pista de audio", "Ese archivo no contiene audio. Elige una pista V1, V2 o V3."); return; }
        pushUndo();
        Clip c; c.path = path; c.hasVideo = info.video; c.hasAudio = info.audio;
        c.sourceOut = info.duration > 0 ? info.duration : 1.0; c.track = track; c.start = nextStart(track);
        clips.append(c); selectedClip = clips.size() - 1; refreshTimeline(); selectClip(selectedClip);
    }
    double nextStart(int track) const {
        double end = 0.0;
        for (const Clip &c : clips) if (c.track == track) end = std::max(end, c.end());
        return end;
    }
    void addTitle() {
        bool ok = false;
        const QString text = QInputDialog::getMultiLineText(this, "Crear título", "Texto del título:", "Mi video", &ok);
        if (!ok || text.trimmed().isEmpty()) return;
        pushUndo(); Clip c; c.isTitle = true; c.title = text; c.titleStyle = "Título"; c.titleLength = 4.0; c.track = 0; c.start = nextStart(0);
        clips.append(c); selectedClip = clips.size() - 1; refreshTimeline(); selectClip(selectedClip);
    }
    void addSubtitle() {
        bool ok = false;
        const QString text = QInputDialog::getMultiLineText(this, "Añadir subtítulo", "Texto (se mostrará abajo):", "Subtítulo", &ok);
        if (!ok || text.trimmed().isEmpty()) return;
        pushUndo(); Clip c; c.isTitle=true; c.titleStyle="Subtítulo"; c.title=text; c.track=2; c.start=currentTimelineTime(); c.titleLength=3.0;
        clips.append(c); selectedClip=clips.size()-1; refreshTimeline(); selectClip(selectedClip);
    }

    double currentTimelineTime() const {
        if (selectedClip >= 0 && selectedClip < clips.size()) {
            const Clip &c = clips[selectedClip];
            if (!c.isTitle) return c.start + std::max(0.0, double(player->position()) / 1000.0 - c.sourceIn) / c.speed;
            return c.start;
        }
        return 0.0;
    }
    void addWatermark() {
        bool ok = false;
        const QString text = QInputDialog::getText(this, "Marca de agua", "Nombre o texto para la marca de agua:", QLineEdit::Normal, "LUMA STUDIO", &ok);
        if (!ok || text.trimmed().isEmpty()) return;
        pushUndo(); Clip c; c.isTitle = true; c.title = text; c.titleStyle = "Marca de agua"; c.track = 2; c.start = 0.0;
        c.titleLength = std::max(5.0, projectDuration); clips.append(c); selectedClip = clips.size()-1; refreshTimeline(); selectClip(selectedClip);
    }
    void importSrt() {
        const QString path = QFileDialog::getOpenFileName(this, "Importar subtítulos", QDir::homePath(), "Subtítulos SubRip (*.srt)");
        if (path.isEmpty()) return;
        QFile f(path); if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) { QMessageBox::warning(this,"Subtítulos","No pude abrir el archivo SRT."); return; }
        const QString text = QString::fromUtf8(f.readAll());
        const QStringList blocks = text.split(QRegularExpression("\\r?\\n\\s*\\r?\\n"), Qt::SkipEmptyParts);
        const QRegularExpression stamp("(\\d{2}):(\\d{2}):(\\d{2})[,\\.](\\d{3})\\s*-->\\s*(\\d{2}):(\\d{2}):(\\d{2})[,\\.](\\d{3})");
        QVector<Clip> parsed;
        auto toSeconds=[](const QStringList &m,int base){ return m[base].toInt()*3600.0+m[base+1].toInt()*60.0+m[base+2].toInt()+m[base+3].toInt()/1000.0; };
        for (const QString &block : blocks) {
            const QStringList lines=block.split(QRegularExpression("\\r?\\n"),Qt::SkipEmptyParts);
            if(lines.size()<3) continue;
            const auto match=stamp.match(lines[1]); if(!match.hasMatch()) continue;
            const QStringList m=match.capturedTexts();
            Clip c; c.isTitle=true; c.titleStyle="Subtítulo"; c.title=lines.mid(2).join(" "); c.start=toSeconds(m,1); c.titleLength=std::max(0.5,toSeconds(m,5)-c.start); c.track=2; parsed.append(c);
        }
        if(parsed.isEmpty()) { QMessageBox::warning(this,"Subtítulos","No encontré subtítulos con formato SRT válido."); return; }
        pushUndo(); for(const Clip &c:parsed) clips.append(c); selectedClip=clips.size()-1; refreshTimeline(); selectClip(selectedClip);
        status->setText(QString("● %1 SUBTÍTULOS IMPORTADOS").arg(parsed.size()));
    }

    void selectClip(int index) {
        if (index < 0 || index >= clips.size()) return;
        selectedClip = index; const Clip &c = clips[index];
        updatingControls = true;
        selectedLabel->setText(c.isTitle ? "Título: " + c.title : QFileInfo(c.path).fileName());
        trackCombo->setCurrentIndex(c.track); inSpin->setValue(c.sourceIn); outSpin->setValue(c.sourceOut); startSpin->setValue(c.start);
        speedSpin->setValue(c.speed); transitionCombo->setCurrentText(c.transition); filterCombo->setCurrentText(c.filter); audioEffectCombo->setCurrentText(c.audioEffect);
        rotationCombo->setCurrentIndex(c.rotation / 90); brightnessSpin->setValue(c.brightness); contrastSpin->setValue(c.contrast); saturationSpin->setValue(c.saturation);
        chromaCheck->setChecked(c.chromaKey); stabilizeCheck->setChecked(c.stabilize); freezeCheck->setChecked(c.freezeLastFrame); freezeSpin->setValue(c.freezeLength);
        zoomInSpin->setValue(c.zoomStart); zoomOutSpin->setValue(c.zoomEnd); xInSpin->setValue(c.xStart); xOutSpin->setValue(c.xEnd); yInSpin->setValue(c.yStart); yOutSpin->setValue(c.yEnd);
        volumeInSpin->setValue(c.volumeStart); volumeOutSpin->setValue(c.volumeEnd);
        audioFadeInSpin->setValue(c.audioFadeIn); audioFadeOutSpin->setValue(c.audioFadeOut);
        updatingControls = false;
        if (!c.isTitle && c.hasVideo) previewPath(c.path);
        refreshTimeline();
    }

    void applyProperties() {
        if (updatingControls || selectedClip < 0 || selectedClip >= clips.size()) return;
        Clip &c = clips[selectedClip];
        const int targetTrack = trackCombo->currentData().toInt();
        if (c.isTitle && targetTrack >= 3) { QMessageBox::information(this,"Pista","Los títulos y subtítulos deben estar en V1, V2 o V3."); return; }
        if (!c.isTitle && !c.hasVideo && targetTrack < 3) { QMessageBox::information(this,"Pista","Este medio solo tiene audio. Asígnalo a A1, A2 o A3."); return; }
        pushUndo();
        c.track = targetTrack; c.sourceIn = inSpin->value(); c.sourceOut = outSpin->value(); c.start = startSpin->value();
        c.speed = speedSpin->value(); c.transition = transitionCombo->currentText(); c.filter = filterCombo->currentText(); c.audioEffect = audioEffectCombo->currentText();
        c.rotation = rotationCombo->currentIndex() * 90; c.brightness = brightnessSpin->value(); c.contrast = contrastSpin->value(); c.saturation = saturationSpin->value();
        c.chromaKey = chromaCheck->isChecked(); c.stabilize = stabilizeCheck->isChecked(); c.freezeLastFrame = freezeCheck->isChecked(); c.freezeLength = freezeSpin->value();
        c.zoomStart = zoomInSpin->value(); c.zoomEnd = zoomOutSpin->value(); c.xStart = xInSpin->value(); c.xEnd = xOutSpin->value(); c.yStart = yInSpin->value(); c.yEnd = yOutSpin->value();
        c.volumeStart = volumeInSpin->value(); c.volumeEnd = volumeOutSpin->value();
        c.audioFadeIn = audioFadeInSpin->value(); c.audioFadeOut = audioFadeOutSpin->value();
        if (!c.isTitle && c.sourceOut <= c.sourceIn) { c.sourceOut = c.sourceIn + 0.1; outSpin->setValue(c.sourceOut); }
        refreshTimeline(); status->setText("● CAMBIOS APLICADOS");
    }

    void splitSelected() {
        if (selectedClip < 0 || selectedClip >= clips.size()) return;
        Clip original = clips[selectedClip]; if (original.isTitle) return;
        const double at = double(player->position()) / 1000.0;
        if (at <= original.sourceIn + 0.05 || at >= original.sourceOut - 0.05) {
            QMessageBox::information(this, "Dividir clip", "Coloca el cabezal dentro del clip que quieres dividir y vuelve a presionar Dividir."); return;
        }
        pushUndo();
        Clip right = original; right.sourceIn = at;
        clips[selectedClip].sourceOut = at;
        right.start = clips[selectedClip].end();
        clips.insert(selectedClip + 1, right); selectedClip++;
        refreshTimeline(); selectClip(selectedClip);
    }
    void removeSelected() {
        if (selectedClip < 0 || selectedClip >= clips.size()) return;
        pushUndo(); clips.removeAt(selectedClip); selectedClip = -1; refreshTimeline();
        selectedLabel->setText("Selecciona un clip de la línea de tiempo");
    }
    void moveSelected(int delta) {
        if (selectedClip < 0 || selectedClip >= clips.size()) return;
        const int other = selectedClip + delta;
        if (other < 0 || other >= clips.size() || clips[other].track != clips[selectedClip].track) return;
        pushUndo(); std::swap(clips[selectedClip], clips[other]); std::swap(clips[selectedClip].start, clips[other].start); selectedClip = other; refreshTimeline(); selectClip(selectedClip);
    }
    void addMarker() {
        if (selectedClip < 0 || selectedClip >= clips.size()) return;
        const Clip &c = clips[selectedClip]; const double local = double(player->position()) / 1000.0;
        const double t = c.start + std::max(0.0, local - c.sourceIn) / c.speed;
        bool ok = false; const QString name = QInputDialog::getText(this, "Marcador", "Nombre:", QLineEdit::Normal, "Marcador", &ok);
        if (!ok) return; pushUndo(); markers.append({t, name}); refreshTimeline();
    }

    void refreshTimeline() {
        projectDuration = 0.0;
        for (const Clip &c : clips) if (!(c.isTitle && c.titleStyle == "Marca de agua")) projectDuration = std::max(projectDuration, c.end());
        for (Clip &c : clips) if (c.isTitle && c.titleStyle == "Marca de agua") c.titleLength = std::max(5.0, projectDuration);
        for (const Clip &c : clips) projectDuration = std::max(projectDuration, c.end());
        timeline->setData(clips, markers, selectedClip, projectDuration + 2, zoomSlider ? zoomSlider->value() : 28);
        if (selectedClip >= 0 && selectedClip < clips.size()) timeline->setPlayhead(clips[selectedClip].start);
    }

    QJsonObject snapshot() const {
        QJsonObject root; QJsonArray ca;
        for (const Clip &c : clips) {
            QJsonObject o; o["path"] = c.path; o["title"] = c.title; o["titleStyle"] = c.titleStyle; o["audioEffect"] = c.audioEffect; o["isTitle"] = c.isTitle; o["hasVideo"] = c.hasVideo; o["hasAudio"] = c.hasAudio;
            o["sourceIn"] = c.sourceIn; o["sourceOut"] = c.sourceOut; o["start"] = c.start; o["titleLength"] = c.titleLength; o["speed"] = c.speed; o["volumeStart"] = c.volumeStart; o["volumeEnd"] = c.volumeEnd;
            o["zoomStart"] = c.zoomStart; o["zoomEnd"] = c.zoomEnd; o["xStart"] = c.xStart; o["xEnd"] = c.xEnd; o["yStart"] = c.yStart; o["yEnd"] = c.yEnd; o["freezeLength"] = c.freezeLength; o["audioFadeIn"] = c.audioFadeIn; o["audioFadeOut"] = c.audioFadeOut;
            o["track"] = c.track; o["rotation"] = c.rotation; o["brightness"] = c.brightness; o["contrast"] = c.contrast; o["saturation"] = c.saturation; o["filter"] = c.filter; o["transition"] = c.transition;
            o["chromaKey"] = c.chromaKey; o["stabilize"] = c.stabilize; o["freezeLastFrame"] = c.freezeLastFrame; ca.append(o);
        }
        root["clips"] = ca; QJsonArray ma; for (const Marker &m : markers) { QJsonObject o; o["time"] = m.time; o["name"] = m.name; ma.append(o); } root["markers"] = ma; return root;
    }
    void pushUndo() { undoStack.append(snapshot()); if (undoStack.size() > 100) undoStack.removeFirst(); redoStack.clear(); }
    void restoreSnapshot(const QJsonObject &root) {
        clips.clear(); markers.clear();
        for (const QJsonValue &v : root.value("clips").toArray()) {
            const QJsonObject o = v.toObject(); Clip c;
            c.path=o.value("path").toString(); c.title=o.value("title").toString(); c.titleStyle=o.value("titleStyle").toString("Título"); c.audioEffect=o.value("audioEffect").toString("Original"); c.isTitle=o.value("isTitle").toBool(); c.hasVideo=o.value("hasVideo").toBool(); c.hasAudio=o.value("hasAudio").toBool();
            c.sourceIn=o.value("sourceIn").toDouble(); c.sourceOut=o.value("sourceOut").toDouble(); c.start=o.value("start").toDouble(); c.titleLength=o.value("titleLength").toDouble(4); c.speed=o.value("speed").toDouble(1); c.volumeStart=o.value("volumeStart").toDouble(1); c.volumeEnd=o.value("volumeEnd").toDouble(1);
            c.zoomStart=o.value("zoomStart").toDouble(1); c.zoomEnd=o.value("zoomEnd").toDouble(1); c.xStart=o.value("xStart").toDouble(); c.xEnd=o.value("xEnd").toDouble(); c.yStart=o.value("yStart").toDouble(); c.yEnd=o.value("yEnd").toDouble(); c.freezeLength=o.value("freezeLength").toDouble(2); c.audioFadeIn=o.value("audioFadeIn").toDouble(0.15); c.audioFadeOut=o.value("audioFadeOut").toDouble(0.15);
            c.track=o.value("track").toInt(); c.rotation=o.value("rotation").toInt(); c.brightness=o.value("brightness").toInt(); c.contrast=o.value("contrast").toInt(100); c.saturation=o.value("saturation").toInt(100); c.filter=o.value("filter").toString("Original"); c.transition=o.value("transition").toString("Corte");
            c.chromaKey=o.value("chromaKey").toBool(); c.stabilize=o.value("stabilize").toBool(); c.freezeLastFrame=o.value("freezeLastFrame").toBool(); clips.append(c);
            if (!c.isTitle && QFileInfo::exists(c.path)) probe(c.path);
        }
        for (const QJsonValue &v : root.value("markers").toArray()) markers.append({v.toObject().value("time").toDouble(), v.toObject().value("name").toString()});
        selectedClip = -1; refreshTimeline();
    }
    void undo() { if (undoStack.isEmpty()) return; redoStack.append(snapshot()); auto s=undoStack.takeLast(); restoreSnapshot(s); }
    void redo() { if (redoStack.isEmpty()) return; undoStack.append(snapshot()); auto s=redoStack.takeLast(); restoreSnapshot(s); }
    void saveProject() {
        QString path = projectPath;
        if (path.isEmpty()) path = QFileDialog::getSaveFileName(this, "Guardar proyecto", QDir::homePath() + "/LumaStudio.luma", "Proyecto LUMA (*.luma)");
        if (path.isEmpty()) return;
        QFile f(path); if (!f.open(QIODevice::WriteOnly)) { QMessageBox::warning(this, "Guardar", "No pude guardar el proyecto."); return; }
        QJsonObject o = snapshot(); o["version"] = 1; o["preset"] = presetCombo->currentData().toString(); o["quality"] = qualityCombo->currentIndex(); f.write(QJsonDocument(o).toJson(QJsonDocument::Indented)); projectPath = path;
        status->setText("● PROYECTO GUARDADO");
    }
    void openProject() {
        const QString path = QFileDialog::getOpenFileName(this, "Abrir proyecto LUMA", QDir::homePath(), "Proyecto LUMA (*.luma)"); if (path.isEmpty()) return;
        QFile f(path); if (!f.open(QIODevice::ReadOnly)) { QMessageBox::warning(this, "Abrir", "No pude leer el proyecto."); return; }
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll()); if (!doc.isObject()) { QMessageBox::warning(this, "Abrir", "El archivo de proyecto no es válido."); return; }
        projectPath = path; restoreSnapshot(doc.object());
        const QString savedPreset = doc.object().value("preset").toString();
        const int presetIndex = presetCombo->findData(savedPreset); if (presetIndex >= 0) presetCombo->setCurrentIndex(presetIndex);
        qualityCombo->setCurrentIndex(doc.object().value("quality").toInt(0));
        mediaBin->clear();
        for (const Clip &c : clips) if (!c.isTitle && QFileInfo::exists(c.path)) addMediaFiles({c.path});
        status->setText("● PROYECTO ABIERTO");
    }

    QString videoFilter(const Clip &c, int width, int height, int fps, double duration, int inputIndex) {
        if (c.isTitle) return {};
        QStringList f;
        f << QString("trim=start=%1:end=%2").arg(c.sourceIn,0,'f',3).arg(c.sourceOut,0,'f',3)
          << "setpts=PTS-STARTPTS" << QString("fps=%1").arg(fps);
        if (c.rotation == 90) f << "transpose=clock";
        else if (c.rotation == 180) f << "hflip" << "vflip";
        else if (c.rotation == 270) f << "transpose=cclock";
        f << QString("scale=%1:%2:force_original_aspect_ratio=increase").arg(width).arg(height)
          << QString("crop=%1:%2").arg(width).arg(height);
        const QString z = QString("min(max(%1+(%2-%1)*on/(%3*%4),0.5),3)").arg(c.zoomStart,0,'f',3).arg(c.zoomEnd,0,'f',3).arg(fps).arg(std::max(0.05,duration));
        const QString x = QString("((iw-iw/zoom)/2)*(1+(%1+(%2-%1)*on/(%3*%4)))").arg(c.xStart,0,'f',3).arg(c.xEnd,0,'f',3).arg(fps).arg(std::max(0.05,duration));
        const QString y = QString("((ih-ih/zoom)/2)*(1+(%1+(%2-%1)*on/(%3*%4)))").arg(c.yStart,0,'f',3).arg(c.yEnd,0,'f',3).arg(fps).arg(std::max(0.05,duration));
        f << QString("zoompan=z='%1':x='%2':y='%3':d=1:s=%4x%5:fps=%6").arg(z).arg(x).arg(y).arg(width).arg(height).arg(fps);
        QString eq = QString("eq=brightness=%1:contrast=%2:saturation=%3").arg(c.brightness / 100.0,0,'f',2).arg(c.contrast / 100.0,0,'f',2).arg(c.saturation / 100.0,0,'f',2);
        f << eq;
        if (c.filter == "Blanco y negro") f << "hue=s=0";
        else if (c.filter == "Sepia") f << "colorchannelmixer=rr=.393:rg=.769:rb=.189:gr=.349:gg=.686:gb=.168:br=.272:bg=.534:bb=.131";
        else if (c.filter == "Cálido") f << "colorbalance=rs=.08:gs=.02:bs=-.04";
        else if (c.filter == "Frío") f << "colorbalance=rs=-.04:gs=.01:bs=.09";
        else if (c.filter == "Negativo") f << "negate";
        else if (c.filter == "Desenfoque") f << "gblur=sigma=8";
        else if (c.filter == "Nitidez") f << "unsharp=5:5:1.0:5:5:0.0";
        else if (c.filter == "Bordes") f << "edgedetect";
        else if (c.filter == "Pixelado") f << "scale=iw/24:ih/24:flags=neighbor" << QString("scale=%1:%2:flags=neighbor").arg(width).arg(height);
        if (c.stabilize) f << "deshake";
        if (c.chromaKey) f << "chromakey=0x00FF00:0.18:0.08";
        f << "format=rgba";
        if (c.transition == "Fundido" || c.transition == "Disolución") f << "fade=t=in:st=0:d=0.6:alpha=1";
        if (c.freezeLastFrame && c.freezeLength > 0) f << QString("tpad=stop_mode=clone:stop_duration=%1").arg(c.freezeLength,0,'f',2);
        f << QString("setpts=PTS+%1/TB").arg(c.start,0,'f',3);
        return QString("[%1:v:0]%2[v%1]").arg(inputIndex).arg(f.join(","));
    }

    void exportVideo() {
        if (exportProcess && exportProcess->state() != QProcess::NotRunning) return;
        if (m_ffmpeg.isEmpty()) m_ffmpeg = ffmpegExecutable("ffmpeg");
        if (m_ffprobe.isEmpty()) m_ffprobe = ffmpegExecutable("ffprobe");
        if (m_ffmpeg.isEmpty() || m_ffprobe.isEmpty()) { showFfmpegHelp(); return; }
        if (clips.isEmpty()) { QMessageBox::information(this, "Exportar", "Añade clips a la línea de tiempo primero."); return; }
        const QString output = QFileDialog::getSaveFileName(this, "Exportar video", QDir::homePath() + "/LumaStudio_Exportacion.mp4", "Video MP4 (*.mp4)");
        if (output.isEmpty()) return;
        exportTemp = std::make_unique<QTemporaryDir>();
        if (!exportTemp->isValid()) { QMessageBox::warning(this, "Exportar", "No pude crear el espacio temporal de exportación."); return; }
        const QStringList dims = presetCombo->currentData().toString().split(':');
        const QStringList wh = dims.value(0).split('x'); const int w=wh.value(0).toInt(), h=wh.value(1).toInt(), fps=dims.value(1).toInt();
        projectDuration = 0.0; for (const Clip &c : clips) projectDuration=std::max(projectDuration,c.end());
        if (projectDuration <= 0) return;
        QStringList args = {"-y", "-hide_banner", "-nostdin", "-progress", "pipe:1"};
        QVector<int> inputIndex(clips.size(), -1); QVector<QString> titlePaths(clips.size()); int inputCount=0;
        for (int i=0; i<clips.size(); ++i) {
            const Clip &c=clips[i];
            if (c.isTitle) {
                const int tw = c.titleStyle == "Marca de agua" ? std::max(220,w/3) : int(w*0.86);
                const int th = c.titleStyle == "Marca de agua" ? std::max(70,h/10) : int(h/3);
                QImage img(tw,th,QImage::Format_ARGB32); img.fill(Qt::transparent);
                QPainter painter(&img); painter.setRenderHint(QPainter::Antialiasing); painter.setRenderHint(QPainter::TextAntialiasing);
                if (c.titleStyle == "Marca de agua") {
                    QFont font("Arial",std::max(16,h/38),QFont::Bold); painter.setFont(font);
                    const QRect r(0, 0, tw, th);
                    painter.setPen(QPen(QColor(0,0,0,180),3)); painter.drawText(r,Qt::AlignRight|Qt::AlignVCenter,c.title);
                    painter.setPen(QColor(255,255,255,185)); painter.drawText(r,Qt::AlignRight|Qt::AlignVCenter,c.title);
                } else if (c.titleStyle == "Subtítulo") {
                    QFont font("Arial",std::max(20,h/24),QFont::DemiBold); painter.setFont(font);
                    const QRect r(0, th/5, tw, th*3/5);
                    painter.setPen(QColor(0,0,0,110)); painter.setBrush(QColor(0,0,0,110)); painter.drawRoundedRect(r.adjusted(15,4,-15,-4),12,12);
                    painter.setPen(QPen(QColor(0,0,0,220),7)); painter.drawText(r,Qt::AlignCenter|Qt::TextWordWrap,c.title);
                    painter.setPen(Qt::white); painter.drawText(r,Qt::AlignCenter|Qt::TextWordWrap,c.title);
                } else {
                    QFont font("Arial",std::max(26,h/14),QFont::Bold); painter.setFont(font);
                    const QRect r(0, 0, tw, th);
                    painter.setPen(QPen(QColor(0,0,0,210),8)); painter.drawText(r,Qt::AlignCenter|Qt::TextWordWrap,c.title);
                    painter.setPen(Qt::white); painter.drawText(r,Qt::AlignCenter|Qt::TextWordWrap,c.title);
                }
                painter.end();
                const QString path=exportTemp->path()+QString("/title_%1.png").arg(i); img.save(path,"PNG"); titlePaths[i]=path;
                inputIndex[i]=inputCount++; args << "-loop" << "1" << "-framerate" << QString::number(fps) << "-t" << QString::number(c.contentLength(),'f',3) << "-i" << path;
            } else { inputIndex[i]=inputCount++; args << "-i" << c.path; }
        }
        const bool anyAudio = std::any_of(clips.begin(),clips.end(),[](const Clip &c){ return !c.isTitle && c.hasAudio && (c.track>=3 || c.track<3); });
        int silenceIndex=-1;
        if (!anyAudio) { silenceIndex=inputCount++; args << "-f" << "lavfi" << "-t" << QString::number(projectDuration,'f',3) << "-i" << "anullsrc=channel_layout=stereo:sample_rate=48000"; }

        QStringList graph;
        graph << QString("color=c=black:s=%1x%2:r=%3:d=%4[base0]").arg(w).arg(h).arg(fps).arg(projectDuration+0.1,0,'f',3);
        QString base="base0"; int vNumber=0;
        QVector<int> order; for(int i=0;i<clips.size();++i) if(clips[i].track<3) order.append(i);
        std::sort(order.begin(),order.end(),[this](int a,int b){ if(clips[a].track!=clips[b].track) return clips[a].track<clips[b].track; return clips[a].start<clips[b].start; });
        for (int i : order) {
            const Clip &c=clips[i]; const int idx=inputIndex[i]; const double len=c.contentLength();
            QString sourceLabel;
            if (c.isTitle) {
                const QString label=QString("title%1").arg(vNumber++); sourceLabel=label;
                graph << QString("[%1:v]trim=duration=%2,setpts=PTS-STARTPTS,format=rgba,fade=t=in:st=0:d=0.3:alpha=1,fade=t=out:st=%5:d=0.3:alpha=1,setpts=PTS+%3/TB[%4]")
                    .arg(idx).arg(c.titleLength,0,'f',3).arg(c.start,0,'f',3).arg(label).arg(std::max(0.0,c.titleLength-0.3),0,'f',3);
            } else {
                const QString definition=videoFilter(c,w,h,fps,len,idx); if(definition.isEmpty()) continue;
                graph << definition; sourceLabel=QString("v%1").arg(idx);
            }
            const QString next=QString("base%1").arg(vNumber++);
            QString x="0";
            QString y="0";
            if (c.isTitle) {
                const QString progress = QString("min(max((t-%1)/%2,0),1)").arg(c.start,0,'f',3).arg(std::max(0.05,c.titleLength),0,'f',3);
                x = QString("(W-w)/2+((W-w)/2)*(%1+(%2-%1)*%3)").arg(c.xStart,0,'f',3).arg(c.xEnd,0,'f',3).arg(progress);
                y = QString("(H-h)/2+((H-h)/2)*(%1+(%2-%1)*%3)").arg(c.yStart,0,'f',3).arg(c.yEnd,0,'f',3).arg(progress);
            } else if (c.transition=="Barrido") x=QString("-W*(1-min(max((t-%1)/0.6,0),1))").arg(c.start,0,'f',3);
            graph << QString("[%1][%2]overlay=x='%3':y='%4':eof_action=pass:shortest=0:enable='between(t,%5,%6)'[%7]")
                .arg(base).arg(sourceLabel).arg(x).arg(y).arg(c.start,0,'f',3).arg(c.end(),0,'f',3).arg(next);
            base=next;
        }
        graph << QString("[%1]format=yuv420p[outv]").arg(base);

        QStringList audioLabels; int audioN=0;
        for(int i=0;i<clips.size();++i) {
            const Clip &c=clips[i]; if(c.isTitle || !c.hasAudio) continue;
            const double len=std::max(0.05,(c.sourceOut-c.sourceIn)/c.speed);
            QStringList af;
            af << QString("atrim=start=%1:end=%2").arg(c.sourceIn,0,'f',3).arg(c.sourceOut,0,'f',3)
               << "asetpts=PTS-STARTPTS";
            if(std::abs(c.speed-1.0)>0.001) af << QString("atempo=%1").arg(c.speed,0,'f',3);
            if(c.audioEffect=="Voz clara") af << "highpass=f=90" << "lowpass=f=9000";
            else if(c.audioEffect=="Compresión") af << "acompressor=threshold=0.125:ratio=3:attack=20:release=250";
            else if(c.audioEffect=="Reducción de ruido") af << "afftdn=nf=-25";
            else if(c.audioEffect=="Eco") af << "aecho=0.8:0.88:500:0.25";
            af << QString("volume='(%1)+((%2)-(%1))*t/%3':eval=frame").arg(c.volumeStart,0,'f',3).arg(c.volumeEnd,0,'f',3).arg(std::max(0.05,len));
            if(c.audioFadeIn>0) af << QString("afade=t=in:st=0:d=%1").arg(std::min(c.audioFadeIn,len),0,'f',3);
            if(c.audioFadeOut>0 && len>c.audioFadeOut) af << QString("afade=t=out:st=%1:d=%2").arg(len-c.audioFadeOut,0,'f',3).arg(c.audioFadeOut,0,'f',3);
            af << QString("adelay=%1|%1").arg(int(c.start*1000));
            const QString label=QString("a%1").arg(audioN++);
            graph << QString("[%1:a:0]%2[%3]").arg(inputIndex[i]).arg(af.join(",")).arg(label); audioLabels.append(label);
        }
        if (silenceIndex>=0) { graph << QString("[%1:a]atrim=duration=%2,asetpts=PTS-STARTPTS[asilence]").arg(silenceIndex).arg(projectDuration,0,'f',3); audioLabels.append("asilence"); }
        if(audioLabels.isEmpty()) { QMessageBox::warning(this,"Exportar","No se pudo preparar la pista de audio."); return; }
        QString audioInputs; for(const QString &l:audioLabels) audioInputs += "["+l+"]";
        graph << QString("%1amix=inputs=%2:duration=longest:dropout_transition=2,apad,atrim=duration=%3[aout]")
            .arg(audioInputs).arg(audioLabels.size()).arg(projectDuration,0,'f',3);

        args << "-filter_complex" << graph.join(";") << "-map" << "[outv]" << "-map" << "[aout]";
        const int crf = qualityCombo->currentIndex()==0 ? 18 : (qualityCombo->currentIndex()==1 ? 22 : 27);
        args << "-c:v" << "libx264" << "-preset" << "medium" << "-crf" << QString::number(crf)
             << "-pix_fmt" << "yuv420p" << "-c:a" << "aac" << "-b:a" << "192k" << "-movflags" << "+faststart"
             << "-t" << QString::number(projectDuration,'f',3) << "-progress" << "pipe:1" << output;

        cancelRequested = false; exportProgress->setValue(0); status->setText("● EXPORTANDO CON FFMPEG…"); exportButton->setEnabled(false); cancelButton->setEnabled(true);
        exportProcess = new QProcess(this); exportProcess->setProgram(m_ffmpeg); exportProcess->setArguments(args); exportProcess->setProcessChannelMode(QProcess::SeparateChannels);
        QObject::connect(exportProcess,&QProcess::readyReadStandardOutput,this,[this]() {
            const QList<QByteArray> lines=exportProcess->readAllStandardOutput().split('\n');
            for(const QByteArray &line:lines) if(line.startsWith("out_time_ms=")) {
                const double sec=line.mid(12).toDouble()/1000000.0;
                if(projectDuration>0) exportProgress->setValue(std::clamp(int(sec*100/projectDuration),0,99));
            }
        });
        QObject::connect(exportProcess,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this,output](int code,QProcess::ExitStatus) {
            const QString err=QString::fromLocal8Bit(exportProcess->readAllStandardError());
            exportButton->setEnabled(true); cancelButton->setEnabled(false);
            if(code==0) { exportProgress->setValue(100); status->setText("● VIDEO EXPORTADO"); QMessageBox::information(this,"Exportación terminada","Tu video quedó guardado en:\n"+output); }
            else if(cancelRequested) { status->setText("● EXPORTACIÓN CANCELADA"); }
            else { status->setText("● ERROR DE EXPORTACIÓN"); QMessageBox::warning(this,"FFmpeg",err.right(2500).isEmpty()?"FFmpeg no pudo completar la exportación.":err.right(2500)); }
            exportProcess->deleteLater(); exportProcess=nullptr; exportTemp.reset();
        });
        QObject::connect(exportProcess,&QProcess::errorOccurred,this,[this](QProcess::ProcessError) {
            if(!exportProcess) return; exportButton->setEnabled(true); cancelButton->setEnabled(false); status->setText("● FFMPEG NO PUDO INICIAR");
        });
        exportProcess->start();
    }
    void cancelExport() { if(exportProcess && exportProcess->state()!=QProcess::NotRunning) { cancelRequested=true; exportProcess->terminate(); QTimer::singleShot(2500,exportProcess,[p=exportProcess](){if(p->state()!=QProcess::NotRunning)p->kill();}); status->setText("● CANCELANDO EXPORTACIÓN…"); } }
    void showFfmpegHelp() {
        QMessageBox::information(this,"Instalar FFmpeg",
            "LUMA STUDIO necesita FFmpeg para leer, editar y exportar video.\n\n"
            "En la Terminal de VS Code, activa tu entorno e instala FFmpeg:\n"
            "conda activate visioncam\n"
            "conda install -c conda-forge ffmpeg\n\n"
            "Después cierra y vuelve a abrir la aplicación.");
    }
};

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("LUMA STUDIO");
    QApplication::setOrganizationName("CapturaInteligente");
    VideoEditor editor;
    editor.show();
    return app.exec();
}
