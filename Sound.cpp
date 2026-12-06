#include "Sound.h"

// Add "winmm" to linker

#include <windows.h>
#include <mmeapi.h>
#include <mmreg.h>

#include <fstream>
#include <vector>
#include <map>
#include <set>

#include "Exception.h"
#include "Basic.h"

#pragma pack(push, 1)
struct RIFFHEADER
{
    uint32_t index;
    uint32_t size;
};

struct FMTDATA
{
    uint16_t audioFormat;
    uint16_t numChannels;
    uint32_t sampleRate;
    uint32_t avgBytesPerSec;
    uint16_t blockAlign;
    uint16_t significantBitsPerSample;
};
#pragma pack(pop)

struct AnyPointerLess
{
    using is_transparent = void;

    template<typename T, typename U>
    bool operator()( const std::shared_ptr<T>& lhs, const std::shared_ptr<U>& rhs ) const
    {
        return lhs < rhs;
    }

    template<typename T, typename U>
    bool operator()( const std::shared_ptr<T>& lhs, U* rhs ) const
    {
        return lhs.get() < rhs;
    }

    template<typename T, typename U>
    bool operator()( T* lhs, const std::shared_ptr<U>& rhs ) const
    {
        return lhs < rhs.get();
    }
};

struct SoundInstance
{
    HWAVEOUT hWaveOut;

    WAVEHDR wave[2];
    bool prepared[2];

    Sound::Data *data;
    bool *playing;

    unsigned shift;
    unsigned bufid;
    unsigned sbuflen;

    SoundInstance( Sound::Data *data, bool* playing, unsigned samplesInBuffer );
    ~SoundInstance();

    bool getBuffer( unsigned index );
    void clearBuffer( unsigned index );
    void processBuffer( unsigned index );

    bool isPlaying() const;

    bool setup();
    bool next();

    static std::set<std::shared_ptr<SoundInstance>, AnyPointerLess> instances;
    static std::vector<std::shared_ptr<SoundInstance>> finished;
};

std::set<std::shared_ptr<SoundInstance>, AnyPointerLess> SoundInstance::instances;
std::vector<std::shared_ptr<SoundInstance>> SoundInstance::finished;

struct Sound::Data
{
    WAVEFORMATEX format;
    std::vector<unsigned char> sound;

    Data( const std::filesystem::path& path )
    {
        std::ifstream file( path, std::ios::binary );
        FMTDATA formatData;
        RIFFHEADER header;
        uint32_t type;

        // File does not exist
        makeException( file );

        makeException( file.read( ( char* )&header, sizeof( header ) ) );
        makeException( file.read( ( char* )&type, sizeof( type ) ) );

        // This is not a correct WAV file
        makeException( header.index == 0x46464952 && type == 0x45564157 );

        while( file.read( ( char* )&header, sizeof( header ) ) )
        {
            if( header.index == 0x20746d66 )
            {
                makeException( sizeof( formatData ) <= header.size );
                makeException( file.read( ( char* )&formatData, sizeof( formatData ) ) );
                file.seekg( header.size - sizeof( formatData ), std::ios::cur );

                format.wFormatTag = formatData.audioFormat;
                format.nChannels = formatData.numChannels;
                format.nSamplesPerSec = formatData.sampleRate;
                format.nAvgBytesPerSec = formatData.avgBytesPerSec;
                format.nBlockAlign = formatData.blockAlign;
                format.wBitsPerSample = formatData.significantBitsPerSample;
                format.cbSize = 0;

                // Compressed WAV files are not supported
                makeException( format.wFormatTag == WAVE_FORMAT_PCM );
            }
            else if( header.index == 0x61746164 )
            {
                auto length = header.size;
                sound.resize( length );
                makeException( file.read( ( char* )sound.data(), length ) );
                return;
            }
            else
            {
                file.seekg( header.size, std::ios::cur );
            }
        }
    };

    static std::shared_ptr<Data> get( const std::filesystem::path& path )
    {
        auto i = tracks.find( path );
        if( i != tracks.end() )
            return i->second;
        return tracks.emplace( path, std::make_shared<Data>( path ) ).first->second;
    }

    static std::map<std::filesystem::path, std::shared_ptr<Data>> tracks;
};

std::map<std::filesystem::path, std::shared_ptr<Sound::Data>> Sound::Data::tracks;

Sound::Sound( const std::filesystem::path& path )
{
    data = Data::get( path );
}

Sound::~Sound()
{}

void Sound::play( unsigned samplesInBuffer )
{
    SoundInstance::finished.clear();
    auto& instance = **SoundInstance::instances.emplace( std::make_shared<SoundInstance>( data.get(), &playing, samplesInBuffer ) ).first;
    playing = instance.setup();
}

bool Sound::isPlaying() const
{
    return playing;
}

SoundInstance::SoundInstance( Sound::Data* _data, bool *p, unsigned samplesInBuffer )
{
    data = _data;
    playing = p;

    sbuflen = data->format.nBlockAlign * samplesInBuffer;
    wave[0].lpData = nullptr;
    wave[1].lpData = nullptr;

    prepared[0] = prepared[1] = false;

    shift = 0;
    bufid = 0;

    auto waveOutProc = []( HWAVEOUT, UINT uMsg, DWORD_PTR dwInstance, DWORD_PTR, DWORD_PTR )
    {
        switch( uMsg )
        {
        case WOM_OPEN:
            break;
        case WOM_CLOSE:
            break;
        case MM_WOM_DONE:
            {
                auto instance = ( SoundInstance* )dwInstance;
                instance->next();
                if( !instance->isPlaying() )
                {
                    auto i = instances.find( instance );
                    if( i != instances.end() )
                    {
                        finished.emplace_back( std::move( *i ) );
                        instances.erase( i );
                        *instance->playing = false;
                    }
                }
            }
            break;
        default:
            break;
        }
    };

    auto callback = ( DWORD_PTR )( void( * )( HWAVEOUT hwo, UINT uMsg, DWORD_PTR dwInstance, DWORD_PTR dwParam1, DWORD_PTR dwParam2 ) )waveOutProc;
    auto userData = ( DWORD_PTR )this;
    auto result = waveOutOpen( &hWaveOut, WAVE_MAPPER, &data->format, callback, userData, CALLBACK_FUNCTION );
    makeException( result == MMSYSERR_NOERROR );
}

SoundInstance::~SoundInstance()
{
    // Sound will be deleted while playing only on program shutdown
    clearBuffer( 0 );
    clearBuffer( 1 );
    waveOutClose( hWaveOut );
}

bool SoundInstance::getBuffer( unsigned index )
{
    clearBuffer( index );
    if( shift < data->sound.size() )
    {
        auto len = wave[index].dwBufferLength = Min( sbuflen, data->sound.size() - shift );
        wave[index].dwFlags = 0;
        wave[index].dwLoops = 0;
        wave[index].dwUser = ( long long unsigned )this;

        processBuffer( index );

        waveOutPrepareHeader( hWaveOut, &wave[index], sizeof( wave[index] ) );
        shift += len;
        prepared[index] = true;

        waveOutWrite( hWaveOut, &wave[index], sizeof( wave[index] ) );
        return true;
    }
    return false;
}

void SoundInstance::clearBuffer( unsigned index )
{
    if( prepared[index] )
    {
        waveOutUnprepareHeader( hWaveOut, &wave[index], sizeof( wave[index] ) );
        prepared[index] = false;
    }
}

void SoundInstance::processBuffer( unsigned index )
{
    wave[index].lpData = ( char* )data->sound.data() + shift;
}

bool SoundInstance::isPlaying() const
{
    return prepared[0] || prepared[1];
}

bool SoundInstance::setup()
{
    // Trying to play sound, that is already playing
    makeException( !isPlaying() );

    shift = 0;
    bufid = 0;
    if( !getBuffer( 0 ) )
        return false;
    getBuffer( 1 );
    return true;

}

bool SoundInstance::next()
{
    // Trying to continue sound, that is not playing
    makeException( isPlaying() );

    bool result = getBuffer( bufid );
    bufid = ( bufid + 1 ) % 2;
    return result;
}
