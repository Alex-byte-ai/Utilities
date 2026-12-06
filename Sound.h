#pragma once

#include <filesystem>

#include "Affine3D.h"

class Sound
{
public:
    struct Data;
private:
    std::shared_ptr<Data> data;
    bool playing;
public:
    Sound( const std::filesystem::path& path );
    ~Sound();

    void play( unsigned samplesInBuffer = 5000 );

    bool isPlaying() const;

    Affine3D soundPosition, listenerPosition;
};
