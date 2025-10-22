#include "gui.h"
#include <QPushButton>
#include <QKeyEvent>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QDebug>
#include <QTimer>
#include "audioengine.h"



GuiWidget   ::GuiWidget(AudioEngine* eng, QWidget* parent)
    : QWidget(parent)
    , engine(eng)
    , recording(false)
    , whiteStyle("background-color:white; border:1px solid black; color:black;")
    , blackStyle("background-color:black; border:1px solid black; color:white;")
    , pressedWhite("background-color:lightgray; border:1px solid black; color:black;")
    , pressedBlack("background-color:gray; border:1px solid black; color:white;")
{
	currentInstrument = PIANO;
    const int whiteKeyWidth = 80, whiteKeyHeight = 180;
    const int blackKeyWidth = 60, blackKeyHeight = 100;

    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setWindowFlag(Qt::WindowMaximizeButtonHint, false);

    auto* whiteLayout = new QHBoxLayout();
    whiteLayout->setSpacing(0);
    auto* blackLayout = new QHBoxLayout();
    blackLayout->setSpacing(0);
    int sideMargin = (whiteKeyWidth - blackKeyWidth) / 2;
    blackLayout->setContentsMargins(sideMargin, 0, sideMargin, 0);

    auto* controlLayout = new QHBoxLayout();
    recordButton = new QToolButton(this);
    recordButton->setText("Start Recording");
    recordButton->setCheckable(true);
    connect(recordButton, &QToolButton::toggled, this, &GuiWidget::recordToggled);

    playButton = new QToolButton(this);
    playButton->setText("Play Track");
    playButton->setCheckable(true);
    connect(playButton, &QToolButton::toggled, this, &GuiWidget::playToggled);

    auto playbackTimer = new QTimer(this);
    playbackTimer->setInterval(10);
    connect(playbackTimer, &QTimer::timeout, this, &GuiWidget::checkPlaybackStatus);
    playbackTimer->start();

	instrumentSelector = new QComboBox(this);
    instrumentSelector->addItem("Piano", QVariant(int(PIANO)));
	instrumentSelector->addItem("Kick", QVariant(int(KICK)));
	instrumentSelector->addItem("8Bit", QVariant(int(Bit)));
	instrumentSelector->setCurrentIndex(0);
    instrumentSelector->setFixedWidth(100);
    instrumentSelector->setFocusPolicy(Qt::NoFocus);

    connect(instrumentSelector,
        QOverload<int>::of(&QComboBox::activated),
        this,
        [this](int type) {
            if (!recording) {
                currentInstrument = static_cast<InstrumentType>(
                    instrumentSelector->itemData(type).toInt());
            }
        });

	trackSelector = new QComboBox(this);
	trackSelector->addItem("Track 1", QVariant(0));
	trackSelector->addItem("Track 2", QVariant(1));
    trackSelector->addItem("Track 3", QVariant(2));
	trackSelector->setFixedWidth(100);
	trackSelector->setFocusPolicy(Qt::NoFocus);

    connect(trackSelector,
        QOverload<int>::of(&QComboBox::activated),
        this,
        [this](int track) {
			engine->setTrackSelected(track);
        });

    clearTrackButton = new QToolButton(this);
    clearTrackButton->setText("Clear Track");
    clearTrackButton->setCheckable(true);
    connect(clearTrackButton, &QToolButton::toggled, this, &GuiWidget::clearTrack);

    playAllTracksButton = new QToolButton(this);
    playAllTracksButton->setText("Play All Tracks");
    playAllTracksButton->setCheckable(true);
    connect(playAllTracksButton, &QToolButton::toggled, this, &GuiWidget::playAllTracks);

    clearAllTracksButton = new QToolButton(this);
    clearAllTracksButton->setText("Clear All Tracks");
    clearAllTracksButton->setCheckable(true);
    connect(clearAllTracksButton, &QToolButton::toggled, this, &GuiWidget::clearAllTracks);

    controlLayout->addWidget(recordButton);
    controlLayout->addWidget(playButton);
    controlLayout->addWidget(playAllTracksButton);
	controlLayout->addWidget(instrumentSelector);
	controlLayout->addWidget(trackSelector);
    controlLayout->addWidget(clearTrackButton);
    controlLayout->addWidget(clearAllTracksButton);


    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setSizeConstraint(QLayout::SetFixedSize);
    mainLayout->addLayout(controlLayout);
    mainLayout->addLayout(blackLayout);
    mainLayout->addLayout(whiteLayout);

    QStringList whiteKeys = { "Z","X","C","V","B","N","M",",",".","/" };
    int whiteSem[] = { 0,2,3,5,7,8,10,12,14,15 };
    for (int i = 0; i < whiteKeys.size(); i++) {
        QString key = whiteKeys[i];
        QPushButton* button = new QPushButton(key, this);
        button->setFixedSize(whiteKeyWidth, whiteKeyHeight);
        button->setStyleSheet(whiteStyle);
        whiteLayout->addWidget(button);
        whiteKeyMap[key] = button;
        semToWhite[key] = whiteSem[i];
    }

    QMap<int, QString> blackLabels = { {1,"S"},{4,"F"},{6,"G"},{9,"J"},{11,"K"},{13,"L"} };
    for (int i = 0; i < whiteKeys.size(); i++) {
        if (i < whiteKeys.size() - 1) {
            int target = whiteSem[i] + 1;
            if (blackLabels.contains(target)) {
                QString key = blackLabels[target];
                QPushButton* button = new QPushButton(key, this);
                button->setFixedSize(blackKeyWidth, blackKeyHeight);
                button->setStyleSheet(blackStyle);
                button->raise();
                blackLayout->addWidget(button);
                blackKeyMap[key] = button;
                semToBlack[key] = target;
            }
            else {
                QWidget* spacer = new QWidget(this);
                spacer->setFixedSize(whiteKeyWidth, blackKeyHeight);
                blackLayout->addWidget(spacer);
            }
        }
        else {
            QWidget* spacer = new QWidget(this);
            spacer->setFixedSize(whiteKeyWidth, blackKeyHeight);
            blackLayout->addWidget(spacer);
        }
    }

    setFocusPolicy(Qt::StrongFocus);
}

void GuiWidget::recordToggled(bool checked) {
    if (checked) {
        engine->getRecordedEvents().clear();
        recordTimer.start();
        recording = true;
        recordButton->setText("Stop Recording");
        engine->getTrack(engine->getTrackSelected()).clear();

        
    }
    else {
        recording = false;
        recordButton->setText("Start Recording");

        for (auto it : engine->getTrack(engine->getTrackSelected())) {
            qDebug() << "Semitone:" << it.semitone
                << "On:" << it.on
                << "Time:" << it.timeStamp
                << "Instrument:" << it.type;
        }
    }
}

void GuiWidget::playToggled(bool checked) {
    if (checked && !engine->getTrack(engine->getTrackSelected()).empty()) {
        playButton->setText("Stop Playing");
        engine->loadPlayback(engine->getRecordedEvents());
        engine->startPlayback();
    }
    else {
        playButton->setText("Play Track");
        engine->stopPlayback();
    }
}

void GuiWidget::keyPressEvent(QKeyEvent* ev) {
    if (ev->isAutoRepeat()) return;
    QString k = QKeySequence(ev->key()).toString().toUpper();
    if (k.isEmpty() || pressed.contains(k)) return;
    pressed.insert(k);
    processKey(k, true);
}

void GuiWidget::keyReleaseEvent(QKeyEvent* ev) {
    if (ev->isAutoRepeat()) return;
    QString k = QKeySequence(ev->key()).toString().toUpper();
    if (!pressed.remove(k)) return;
    processKey(k, false);
}

void GuiWidget::processKey(const QString& k, bool isPressed) {
    int sem = -1;
    if (whiteKeyMap.contains(k)) {
        sem = semToWhite[k];
        whiteKeyMap[k]->setStyleSheet(isPressed ? pressedWhite : whiteStyle);
    }
    else if (blackKeyMap.contains(k)) {
        sem = semToBlack[k];
        blackKeyMap[k]->setStyleSheet(isPressed ? pressedBlack : blackStyle);
    }
    if (sem < 0) return;
    engine->postNoteEvent(sem, isPressed, this->currentInstrument);
    if (recording) {
        double sec = recordTimer.elapsed() / 1000.0;
        engine->getTrack(engine->getTrackSelected()).push_back({ sem, isPressed, sec, currentInstrument });
    }
}

void GuiWidget::checkPlaybackStatus() {
    if (!engine->checkPlaybackActive() && playButton->isChecked()) {
        playButton->setChecked(false);
    }

    if (!engine->checkPlaybackActive() && playAllTracksButton->isChecked()) {
        playAllTracksButton->setChecked(false);
    }
}

void GuiWidget::clearTrack(bool checked) {
    if (checked) {
        engine->getTrack(engine->getTrackSelected()).clear();
        clearTrackButton->setChecked(false);
    }
}

void GuiWidget::playAllTracks(bool checked) {
    if (checked) {
        playAllTracksButton->setText("Stop Playing");
		engine->setPlayAllTracksActive(true);
    }
    else {
        playAllTracksButton->setText("Play All Tracks");
        engine->stopPlayback();
		engine->setPlayAllTracksActive(false);
    }
}

void GuiWidget::clearAllTracks(bool checked) {
    if (checked) {
        for (int i = 0; i < 3; i++) {
			engine->getTrack(i).clear();
        }
        clearAllTracksButton->setChecked(false);
    }
}

void GuiWidget::exportTracks(bool checked) {
	if (checked) {
		engine->exportTracksToWav("output1.wav");
		exportTracksButton->setChecked(false);
	}
}
