#ifndef AUDIO_ENGINE_H
#define AUDIO_ENGINE_H

#include <portaudio.h>
#include <sndfile.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>
#include <memory>
#include <string>

#define PI               3.14159265358979323846
#define BASE_FREQUENCY   110.0
#define MAX_SEMITONES    15
#define MAX_TRACKS       3
static constexpr int EVENT_BUF_SIZE = 1024;

enum InstrumentType {
    PIANO = 0,
    KICK = 1,
    Bit = 2
};

struct RecordedEvent {
    int semitone;
    bool on;
    double timeStamp;
    InstrumentType type;
};


class Envelope {
public:
    Envelope() = default;
    Envelope(double attack, double decay, double release,
        double sustain, double startingAmplitude)
        : attack(attack), decay(decay), release(release),
        sustain(sustain), startAmp(startingAmplitude),
        sampleRate(44100), noteOn(false),
        timePressed(0), timeReleased(0), t(0)
    {
    }

    void notePressed() { noteOn = true; timePressed = t; }
    void noteReleased() { noteOn = false; timeReleased = t; }
    void advance() { t++; }

    double getAmplitude() {
        double amplitude = 0.0;
        if (noteOn) {
            double dt = double(t - timePressed) / sampleRate;
            if (dt <= attack) amplitude = (dt / attack) * startAmp;
            else if (dt <= attack + decay) {
                double x = (dt - attack) / decay;
                amplitude = startAmp + x * (sustain - startAmp);
            }
            else amplitude = sustain;
        }
        else {
            double dt = double(t - timeReleased) / sampleRate;
            if (dt < release) amplitude = sustain * (1.0 - dt / release);
            else amplitude = 0.0;
        }
        return amplitude;
    }

private:
    double attack, decay, release, sustain, startAmp;
    int sampleRate;
    bool noteOn;
    unsigned long long timePressed, timeReleased, t;
};

class Oscillator {
public:
    enum WaveType { SINE, SQUARE, TRIANGLE, SAW_ANALOG, SAW_DIGITAL, NOISE };

    static float getWave(WaveType type, double time, double frequency,
        double lfofrequency = 0.0, double lfoAmp = 0.0, double custom = 50.0)
    {
        double mF = frequency + lfoAmp * sin(2 * PI * lfofrequency * time);
        switch (type) {
        case SINE:     return float(sin(2 * PI * mF * time));
        case SQUARE:   return sin(2 * PI * mF * time) > 0 ? 1.0f : -1.0f;
        case TRIANGLE: return float(asin(sin(2 * PI * mF * time)) * (2.0 / PI));
        case SAW_ANALOG: {
            float out = 0.0f;
            for (int n = 1; n < custom; ++n)
                out += sin(n * 2 * PI * mF * time) / n;
            return out * (2.0f / PI);
        }
        case SAW_DIGITAL:
            return float((2.0 / PI) * (mF * PI * fmod(time, 1.0 / mF) - PI / 2.0));
        case NOISE:
            return 2.0f * (rand() / float(RAND_MAX)) - 1.0f;
        }
        return 0.0f;
    }
};

class Instrument {
protected:
    Envelope envelope;
    double basefrequency;
public:
    virtual float getRaw(double t, double f) = 0;
    void noteOn() { envelope.notePressed(); }
    void noteOff() { envelope.noteReleased(); }
    void advance() { envelope.advance(); }
    double amplitude() { return envelope.getAmplitude(); }
    double getBaseFrequency() { return basefrequency; }
    virtual ~Instrument() = default;
};

class PianoIsh : public Instrument {
public:
    PianoIsh() {
        envelope = Envelope(0.005, 0.3, 0.6, 0.4, 1.0);
        basefrequency = 220.0;
    }
    float getRaw(double t, double f) override {
        return 0.6f * Oscillator::getWave(Oscillator::SINE, t, f)
            + 0.2f * Oscillator::getWave(Oscillator::SAW_ANALOG, t, f, 0, 0, 7)
            + 0.15f * Oscillator::getWave(Oscillator::TRIANGLE, t, f * 2.0);
    }
};

class KickInstrument : public Instrument {
public:
    KickInstrument() {
        envelope = Envelope(0.001, 0.2, 0.3, 0.0, 1.0);
        pitchDropRate = 30.0;
        basefrequency = 110.0;
    }
    float getRaw(double time, double frequency) override {
        double sweptfrequency = std::max(50.0, frequency - pitchDropRate * time);
        return 0.7f * Oscillator::getWave(Oscillator::SINE, time, sweptfrequency)
            + 0.05f * Oscillator::getWave(Oscillator::NOISE, time, 0.0);
    }
private:
    double pitchDropRate;
};

class Bell8Bit : public Instrument {
public:
    Bell8Bit() {
        envelope = Envelope(0.01, 1.0, 1.0, 0.0, 0.5);
        basefrequency = 220.0;
    }
    float getRaw(double t, double f) override {
        return Oscillator::getWave(Oscillator::SINE, t, f)
            + 0.5f * Oscillator::getWave(Oscillator::TRIANGLE, t, f * 2.0)
            + 0.3f * Oscillator::getWave(Oscillator::SAW_ANALOG, t, f, 0, 0, 7);
    }
};

class Punchy8Bit : public Instrument {
public:
    Punchy8Bit() {
        envelope = Envelope(0.001, 0.05, 0.1, 0.0, 1.0);
        basefrequency = 220.0;
    }
    float getRaw(double t, double f) override {
        float mix = (1.0f * Oscillator::getWave(Oscillator::SQUARE, t, f)
            + 0.5f * Oscillator::getWave(Oscillator::SQUARE, t, f * 2.0)
            + 0.3f * Oscillator::getWave(Oscillator::NOISE, t, 0.0))
            / (1.0f + 0.5f + 0.3f);
        mix = std::floor(mix * 7.0f) / 7.0f;
        return mix;
    }
};

class AudioData {
    double sampleRate = 44100.0, time = 0.0, frequency = 0.0;
    std::shared_ptr<Instrument> instrument;
public:
    AudioData() = default;
    AudioData(std::shared_ptr<Instrument> i) : instrument(i) {}
    void setfrequency(int sem, double basefrequency) {
        frequency = basefrequency * pow(2.0, sem * (1.0 / 12.0));
    }
    void on() { if (instrument) instrument->noteOn(); }
    void off() { if (instrument) instrument->noteOff(); }
    float nextSample() {
        instrument->advance();
        float raw = instrument->getRaw(time, frequency);
        float a = float(instrument->amplitude());
        time += 1.0 / sampleRate;
        return raw * a;
    }
    double getAmplitude() { return instrument->amplitude(); }
    double getBaseFrequency() { return instrument->getBaseFrequency(); }
};

class Voice {
    int semitone;
    bool active;
    AudioData audio;
public:
    Voice() : semitone(0), active(false), audio() {}
    Voice(int semitone)
        : semitone(semitone), active(true),
        audio(std::make_shared<PianoIsh>())
    {
        audio.setfrequency(semitone, audio.getBaseFrequency());
        audio.on();
    }
    Voice(int semitone, std::shared_ptr<Instrument> instrument) {
        this->semitone = semitone;
        active = true;
        audio = AudioData(instrument);
        audio.setfrequency(semitone, audio.getBaseFrequency());
        audio.on();
    }

    int getId() { return semitone; }
    bool isActive() { return active; }
    void release() { audio.off(); active = false; }
    float next() { return audio.nextSample(); }
    double getAmplitude() { return audio.getAmplitude(); }
};


// --- Main AudioEngine Class Declaration ---

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    void start();
    void stop();
    void postNoteEvent(int sem, bool on, InstrumentType instrument);
    bool checkPlaybackActive();
    std::vector<RecordedEvent>& getRecordedEvents();
    void loadPlayback(const std::vector<RecordedEvent>& events);
    void startPlayback();
    void stopPlayback();
    void setTrackSelected(int track);
    int getTrackSelected();
    std::vector<RecordedEvent>& getTrack(int track);
    void setPlayAllTracksActive(bool active);
    void exportTracksToWav(const std::string& filename);

private:
    PaStream* stream = nullptr;
    std::atomic<int> head, tail;
    RecordedEvent events[EVENT_BUF_SIZE];
    std::vector<Voice> voices;
    std::vector<RecordedEvent> recordedEvents;
    std::vector<RecordedEvent> playbackEvents;
    std::vector<std::vector<RecordedEvent>> tracks;
    bool playAllTracksActive = false;
    int trackSelected = 0;
    bool playbackActive = false;
    size_t playbackIndex = 0;
    unsigned long frameCounter = 0;
    static constexpr double sampleRate = 44100.0;

    void prepareAllTracks();

    static int paCallback(const void* inputBuffer, void* outputBuffer,
        unsigned long framesPerBuffer,
        const PaStreamCallbackTimeInfo* timeInfo,
        PaStreamCallbackFlags statusFlags,
        void* userData);
};

#endif // AUDIO_ENGINE_H