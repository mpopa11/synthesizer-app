#include "AudioEngine.h"
#include <windows.h> // For SetThreadPriority

// --- AudioEngine Method Definitions ---

AudioEngine::AudioEngine() {
    Pa_Initialize();
    head.store(0);
    tail.store(0);
    tracks.resize(MAX_TRACKS);
}

AudioEngine::~AudioEngine() {
    stop();
    Pa_Terminate();
}

void AudioEngine::start() {
    Pa_OpenDefaultStream(&stream,
        0, 2, paFloat32,
        44100, 1024, // Using a power-of-2 buffer size is common
        &AudioEngine::paCallback, this);
    Pa_StartStream(stream);
}

void AudioEngine::stop() {
    if (stream) {
        Pa_StopStream(stream);
        Pa_CloseStream(stream);
        stream = nullptr;
    }
}

void AudioEngine::postNoteEvent(int sem, bool on, InstrumentType instrument) {
    int h = head.load(std::memory_order_relaxed);
    int index = (h + 1) & (EVENT_BUF_SIZE - 1);
    if (index != tail.load(std::memory_order_acquire)) {
        events[h].semitone = sem;
        events[h].on = on;
        events[h].type = instrument;
        head.store(index, std::memory_order_release);
    }
}

bool AudioEngine::checkPlaybackActive() {
    return playbackActive;
}

std::vector<RecordedEvent>& AudioEngine::getRecordedEvents() {
    return recordedEvents;
}

void AudioEngine::loadPlayback(const std::vector<RecordedEvent>& events) {
    playbackEvents = events;
}

void AudioEngine::startPlayback() {
    playbackActive = true;
    playbackIndex = 0;
    frameCounter = 0;
}

void AudioEngine::stopPlayback() {
    playbackActive = false;
}

void AudioEngine::setTrackSelected(int track) {
    trackSelected = track;
}

int AudioEngine::getTrackSelected() {
    return trackSelected;
}

std::vector<RecordedEvent>& AudioEngine::getTrack(int track) {
    return tracks.at(track);
}

void AudioEngine::setPlayAllTracksActive(bool active) {
    playAllTracksActive = active;
    if (active) {
        prepareAllTracks();
        playbackActive = true;
        playbackIndex = 0;
        frameCounter = 0;
    }
    else {
        playbackActive = false;
    }
}

void AudioEngine::exportTracksToWav(const std::string& filename) {
    std::vector<RecordedEvent> allEvents;
    for (auto& track : tracks) {
        allEvents.insert(allEvents.end(), track.begin(), track.end());
    }

    if (allEvents.empty()) return;

    std::sort(allEvents.begin(), allEvents.end(),
        [](auto& a, auto& b) { return a.timeStamp < b.timeStamp; });

    double duration = allEvents.back().timeStamp + 2.0; // Add 2 seconds for release tails
    sf_count_t frames = static_cast<sf_count_t>(duration * sampleRate);

    SF_INFO sfinfo;
    sfinfo.format = SF_FORMAT_WAV | SF_FORMAT_PCM_16;
    sfinfo.samplerate = static_cast<int>(sampleRate);
    sfinfo.channels = 2; // Stereo output

    SNDFILE* outfile = sf_open(filename.c_str(), SFM_WRITE, &sfinfo);
    if (!outfile) return;

    int eventsIndex = 0;
    std::vector<Voice> localVoices;

    for (sf_count_t i = 0; i < frames; i++) {
        double seconds = double(i) / sampleRate;

        while (eventsIndex < allEvents.size() && allEvents[eventsIndex].timeStamp <= seconds) {
            auto& e = allEvents[eventsIndex];
            if (e.on) {
                std::shared_ptr<Instrument> instrument;
                switch (e.type) {
                case PIANO: instrument = std::make_shared<PianoIsh>(); break;
                case KICK:  instrument = std::make_shared<KickInstrument>(); break;
                case Bit:   instrument = std::make_shared<Punchy8Bit>(); break;
                }
                localVoices.emplace_back(e.semitone, instrument);
            }
            else {
                for (auto& voice : localVoices) {
                    if (voice.getId() == e.semitone && voice.isActive()) {
                        voice.release();
                    }
                }
            }
            eventsIndex++;
        }

        float sum = 0.0f;
        int count = 0;
        for (auto it = localVoices.begin(); it != localVoices.end();) {
            float s = it->next();
            sum += s;
            count++;
            if (!it->isActive() && it->getAmplitude() < 1e-5) {
                it = localVoices.erase(it);
            }
            else {
                ++it;
            }
        }

        float mix = (count > 0) ? sum * (1.0f / std::sqrt(float(count))) : 0.0f;
        mix = std::tanh(mix * 1.5f);
        mix = std::clamp(mix, -1.0f, 1.0f);

        short sample = static_cast<short>(mix * 32767.0f);
        short samples[2] = { sample, sample }; // Write stereo frame
        sf_writef_short(outfile, samples, 1);
    }
    sf_close(outfile);
}

void AudioEngine::prepareAllTracks() {
    playbackEvents.clear();
    for (auto& track : tracks) {
        playbackEvents.insert(
            playbackEvents.end(),
            track.begin(),
            track.end()
        );
    }
    if (!playbackEvents.empty()) {
        std::sort(playbackEvents.begin(), playbackEvents.end(),
            [](auto& a, auto& b) { return a.timeStamp < b.timeStamp; });
    }
}

int AudioEngine::paCallback(const void*, void* outBuf,
    unsigned long frames,
    const PaStreamCallbackTimeInfo*,
    PaStreamCallbackFlags, void* userData)
{
    auto* engine = static_cast<AudioEngine*>(userData);
    auto* out = static_cast<float*>(outBuf);

    static bool prio = false;
    if (!prio) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        prio = true;
    }

    if (!engine->playAllTracksActive) {
        engine->playbackEvents = engine->getTrack(engine->getTrackSelected());
    }

    // Process live NoteEvents
    int t = engine->tail.load(std::memory_order_relaxed);
    int h = engine->head.load(std::memory_order_acquire);
    while (t != h) {
        auto& e = engine->events[t];
        if (e.on) {
            std::shared_ptr<Instrument> instrument;
            switch (e.type) {
            case PIANO: instrument = std::make_shared<PianoIsh>(); break;
            case KICK:  instrument = std::make_shared<KickInstrument>(); break;
            case Bit:   instrument = std::make_shared<Punchy8Bit>(); break;
            }
            engine->voices.emplace_back(e.semitone, instrument);
        }
        else {
            for (auto& v : engine->voices) {
                if (v.getId() == e.semitone && v.isActive()) {
                    v.release();
                }
            }
        }
        t = (t + 1) & (EVENT_BUF_SIZE - 1);
    }
    engine->tail.store(t, std::memory_order_release);

    // Frame loop
    for (unsigned long i = 0; i < frames; ++i) {
        double seconds = double(engine->frameCounter + i) / sampleRate;

        // Inject playback events
        while (engine->playbackActive
            && engine->playbackIndex < engine->playbackEvents.size()
            && engine->playbackEvents[engine->playbackIndex].timeStamp <= seconds)
        {
            auto& re = engine->playbackEvents[engine->playbackIndex++];
            engine->postNoteEvent(re.semitone, re.on, re.type);
        }

        // Sum and count voices
        float sum = 0.0f;
        int count = 0;
        for (auto it = engine->voices.begin(); it != engine->voices.end();) {
            float s = it->next();
            sum += s;
            count++;
            if (!it->isActive() && it->getAmplitude() < 1e-5) {
                it = engine->voices.erase(it);
            }
            else {
                ++it;
            }
        }

        float mix = (count > 0) ? sum * (1.0f / std::sqrt(float(count))) : 0.0f;
        mix = std::tanh(mix * 1.5f);
        mix = std::clamp(mix, -1.0f, 1.0f);

        // Output to stereo channels
        *out++ = mix;
        *out++ = mix;
    }

    engine->frameCounter += frames;
    if (engine->playbackActive && engine->playbackIndex >= engine->playbackEvents.size())
    {
        engine->playbackActive = false;
    }

    return paContinue;
}