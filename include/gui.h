#ifndef GUI_H
#define GUI_H

#include <QWidget>
#include <QMap>
#include <QSet>
#include <QHash>
#include <QString>
#include <QToolButton>
#include <QElapsedTimer>
#include <QComboBox>

#include "audioengine.h" 

class AudioEngine;
class QPushButton;
class QKeyEvent;

class GuiWidget : public QWidget {
    Q_OBJECT

public:
    explicit GuiWidget(AudioEngine* engine, QWidget* parent = nullptr);
    InstrumentType currentInstrument;

protected:
    void keyPressEvent(QKeyEvent* ev) override;
    void keyReleaseEvent(QKeyEvent* ev) override;

private slots:
    void recordToggled(bool checked);
    void playToggled(bool checked);
    void clearTrack(bool checked);
	void playAllTracks(bool checked);
    void clearAllTracks(bool checked);
	void exportTracks(bool checked);
    void checkPlaybackStatus();

private:
    void processKey(const QString& key, bool isPressed);
    AudioEngine* engine;
    QMap<QString, QPushButton*> whiteKeyMap;
    QMap<QString, QPushButton*> blackKeyMap;
    QSet<QString> pressed;
    QHash<QString, int> semToWhite;
    QHash<QString, int> semToBlack;
    QToolButton* recordButton;
    QToolButton* playButton;
    QToolButton* clearTrackButton;
    QToolButton* playAllTracksButton;
    QToolButton* clearAllTracksButton;
	QToolButton* exportTracksButton;
	QComboBox* instrumentSelector;
	QComboBox* trackSelector;
    QElapsedTimer recordTimer;
    bool recording;
    const QString whiteStyle;
    const QString blackStyle;
    const QString pressedWhite;
    const QString pressedBlack;
};

#endif
