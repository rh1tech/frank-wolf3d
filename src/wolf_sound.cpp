/*
 * frank-wolf3d — the engine's sound manager (id_sd.h): intenseflow's
 * id_sd.cpp with its output replaced. Core 1 mixes all of it between the
 * picture's interrupts (the OPL2, the digitized sounds straight from their
 * 7 kHz pages, the PC speaker), into frank-sdk's ring.
 *
 * None of this is in the game block (wolf_mem.h): core 1 reads it any time.
 *
 * Copyright (C) 1992 id Software, 2003-2011 Moritz Kroll and the intenseflow
 * authors; changes Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "wl_def.h"

#include "emu8950.h"
#include "frank/audio.h"
#include "hardware/sync.h"
#include "pico/mutex.h"
#include "pico/stdlib.h"
#include "wolf_glue.h"
extern "C" {
#include "wolf_cfg.h"
#include "wolf_video.h"
}

#define ORIGSAMPLERATE 7042
#define RATE 49716               /* the OPL2's own: nothing to resample for a DAC */
#define HDMI_RATE 44100
#define TICK_FRAMES 71           /* the music's 700 Hz */
#define OPL_GAIN 512             /* /256: emu8950 is half as loud as the original's Nuked OPL3 (measured) */
#define AHEAD 1024               /* frames kept queued: 20 ms */
#ifndef FRANK_AUDIO_RING
#define FRANK_AUDIO_RING 2048
#endif

/* the two cores' lock: core 1 has it while it makes a tick's 71 frames */
auto_init_recursive_mutex(audioMutex);
#define LOCK() recursive_mutex_enter_blocking(&audioMutex)
#define UNLOCK() recursive_mutex_exit(&audioMutex)

typedef struct
{
    uint32_t startpage;
    uint32_t length;
} digiinfo;

typedef struct
{
    const byte *data;      // NULL: idle
    uint32_t len, pos;     // samples, 16.16 within the next
    uint32_t frac;
    Uint32 started;
    int left, right;       // gain, 0 to 255
} digichannel;

#define PAN_MAX 255
#define RESERVED_CHANNELS 2 // player and boss weapon sounds

static digichannel digichannels[NUM_DIGI_CHANNELS];
static Uint32 playcounter;
static OPL *opl;
static volatile bool sound_open, sound_paused, sound_hdmi;

globalsoundpos channelSoundPos[NUM_DIGI_CHANNELS];

//      Global variables
        boolean         AdLibPresent,
                        SoundBlasterPresent,SBProPresent,
                        SoundPositioned;
        SDMode          SoundMode;
        SMMode          MusicMode;
        SDSMode         DigiMode;
static  byte          **SoundTable;
        int             DigiMap[LASTSOUND];
        int             DigiChannel[STARTMUSIC - STARTDIGISOUNDS];

//      Internal variables
static  boolean                 SD_Started;
static  boolean                 nextsoundpos;
static  soundnames              SoundNumber;
static  soundnames              DigiNumber;
static  word                    SoundPriority;
static  word                    DigiPriority;
static  int                     LeftPosition;
static  int                     RightPosition;

        word                    NumDigi;
static  digiinfo               *DigiList;
static  boolean                 DigiPlaying;

//      PC Sound variables
static  volatile byte           pcLastSample;
static  byte *                  pcSound;
static  longword                pcLengthLeft;

//      AdLib variables
static  byte *                  alSound;
static  byte                    alBlock;
static  longword                alLengthLeft;
static  longword                alTimeCount;
static  Instrument              alZeroInst;

//      Sequencer variables
static  volatile boolean        sqActive;
static  word                   *sqHack;
static  word                   *sqHackPtr;
static  int                     sqHackLen;
static  int                     sqHackSeqLen;
static  longword                sqHackTime;

#define alOut(n,b) OPL_writeReg(opl, n, b)

static void SDL_SoundFinished(void)
{
	SoundNumber   = (soundnames)0;
	SoundPriority = 0;
}


///////////////////////////////////////////////////////////////////////////
//
//      SDL_PCPlaySound() - Plays the specified sound on the PC speaker
//
///////////////////////////////////////////////////////////////////////////
static void
SDL_PCPlaySound(PCSound *sound)
{
        pcLastSample = -1;
        pcLengthLeft = sound->common.length;
        pcSound = sound->data;
}

///////////////////////////////////////////////////////////////////////////
//
//      SDL_PCStopSound() - Stops the current sound playing on the PC Speaker
//
///////////////////////////////////////////////////////////////////////////
static void
SDL_PCStopSound(void)
{
    LOCK();     // core 1 may be reading it
    pcSound = 0;
    UNLOCK();
}

///////////////////////////////////////////////////////////////////////////
//
//      SDL_ShutPC() - Turns off the pc speaker
//
///////////////////////////////////////////////////////////////////////////
static void
SDL_ShutPC(void)
{
        pcSound = 0;
}

// Stops the channel and notifies the sound position tracking.
static void HaltDigiChannel(const int channel)
{
    if (digichannels[channel].data)
    {
        digichannels[channel].data = NULL;
        channelSoundPos[channel].valid = 0;
    }
}

// Returns an idle general channel, or else the one playing the longest.
static int FindDigiChannel(void)
{
    int oldest = -1;

    for (int i = RESERVED_CHANNELS; i < NUM_DIGI_CHANNELS; i++)
    {
        if (!digichannels[i].data)
            return i;
        if (oldest == -1 || digichannels[i].started < digichannels[oldest].started)
            oldest = i;
    }

    return oldest;
}

void
SD_StopDigitized(void)
{
    DigiPlaying = false;
    DigiNumber = (soundnames) 0;
    DigiPriority = 0;
    SoundPositioned = false;
    if ((DigiMode == sds_PC) && (SoundMode == sdm_PC))
        SDL_SoundFinished();

    switch (DigiMode)
    {
        case sds_PC:
            SDL_PCStopSound();
            break;
        case sds_SoundBlaster:
            LOCK();
            for (int i = 0; i < NUM_DIGI_CHANNELS; i++)
                HaltDigiChannel(i);
            UNLOCK();
            break;
        default:
            break;
    }
}

int SD_GetChannelForDigi(int which)
{
    if(DigiChannel[which] != -1) return DigiChannel[which];

    return FindDigiChannel();
}

void SD_SetPosition(int channel, int leftpos, int rightpos)
{
    if((leftpos < 0) || (leftpos > 15) || (rightpos < 0) || (rightpos > 15)
            || ((leftpos == 15) && (rightpos == 15)))
        Quit("SD_SetPosition: Illegal position");

    switch (DigiMode)
    {
        case sds_SoundBlaster:
            LOCK();
            digichannels[channel].left = ((15 - leftpos) << 4) + 15;
            digichannels[channel].right = ((15 - rightpos) << 4) + 15;
            UNLOCK();
            break;
        default:
            break;
    }
}

// the sounds are played from their pages
void SD_PrepareSound(int which)
{
    if(DigiList == NULL)
        Quit("SD_PrepareSound(%i): DigiList not initialized!\n", which);

    if(PM_GetSound(DigiList[which].startpage) + DigiList[which].length >= PM_GetEnd())
        Quit("SD_PrepareSound(%i): Sound reaches out of page file!\n", which);
}

int SD_PlayDigitized(word which,int leftpos,int rightpos)
{
    if (!DigiMode)
        return -1;

    if (which >= NumDigi)
        Quit("SD_PlayDigitized: bad sound number %i", which);

    LOCK();

    const int channel = SD_GetChannelForDigi(which);
    digichannel *const ch = &digichannels[channel];

    HaltDigiChannel(channel);
    ch->left = ch->right = PAN_MAX;
    SD_SetPosition(channel, leftpos,rightpos);

    DigiPlaying = true;

    ch->len = DigiList[which].length;
    ch->pos = ch->frac = 0;
    ch->started = playcounter++;
    ch->data = ch->len > 1 ? PM_GetSound(DigiList[which].startpage) : NULL;

    UNLOCK();

    return channel;
}

void
SD_SetDigiDevice(SDSMode mode)
{
    boolean devicenotpresent;

    if (mode == DigiMode)
        return;

    SD_StopDigitized();

    devicenotpresent = false;
    switch (mode)
    {
        case sds_SoundBlaster:
            if (!SoundBlasterPresent)
                devicenotpresent = true;
            break;
        default:
            break;
    }

    if (!devicenotpresent)
    {
        DigiMode = mode;

#ifdef NOTYET
        SDL_SetTimerSpeed();
#endif
    }
}

void
SDL_SetupDigi(void)
{
    // Correct padding enforced by PM_Startup()
    word *soundInfoPage = (word *) (void *) PM_GetPage(ChunksInFile-1);
    NumDigi = (word) PM_GetPageSize(ChunksInFile - 1) / 4;

    DigiList = (digiinfo *) malloc(NumDigi * sizeof(digiinfo));
    int i;
    for(i = 0; i < NumDigi; i++)
    {
        // Calculate the size of the digi from the sizes of the pages between
        // the start page and the start page of the next sound

        DigiList[i].startpage = soundInfoPage[i * 2];
        if((int) DigiList[i].startpage >= ChunksInFile - 1)
        {
            NumDigi = i;
            break;
        }

        int lastPage;
        if(i < NumDigi - 1)
        {
            lastPage = soundInfoPage[i * 2 + 2];
            if(lastPage == 0 || lastPage + PMSoundStart > ChunksInFile - 1) lastPage = ChunksInFile - 1;
            else lastPage += PMSoundStart;
        }
        else lastPage = ChunksInFile - 1;

        int size = 0;
        for(int page = PMSoundStart + DigiList[i].startpage; page < lastPage; page++)
            size += PM_GetPageSize(page);

        // Don't include padding of sound info page, if padding was added
        if(lastPage == ChunksInFile - 1 && PMSoundInfoPagePadded) size--;

        // Patch lower 16-bit of size with size from sound info page.
        // The original VSWAP contains padding which is included in the page size,
        // but not included in the 16-bit size. So we use the more precise value.
        if((size & 0xffff0000) != 0 && (size & 0xffff) < soundInfoPage[i * 2 + 1])
            size -= 0x10000;
        size = (size & 0xffff0000) | soundInfoPage[i * 2 + 1];

        DigiList[i].length = size;
    }

    for(i = 0; i < LASTSOUND; i++)
    {
        DigiMap[i] = -1;
        DigiChannel[i] = -1;
    }
}

//      AdLib Code

///////////////////////////////////////////////////////////////////////////
//
//      SDL_ALStopSound() - Turns off any sound effects playing through the
//              AdLib card
//
///////////////////////////////////////////////////////////////////////////
static void
SDL_ALStopSound(void)
{
    // [DenisBelmondo] backport ecwolf/k1n9_duk3 fixes
    LOCK();

    alSound = 0;
    alOut(alFreqH + 0, 0);

    UNLOCK();
}

static void
SDL_AlSetFXInst(Instrument *inst)
{
    byte c,m;

    m = 0;      // modulator cell for channel 0
    c = 3;      // carrier cell for channel 0
    alOut(m + alChar,inst->mChar);
    alOut(m + alScale,inst->mScale);
    alOut(m + alAttack,inst->mAttack);
    alOut(m + alSus,inst->mSus);
    alOut(m + alWave,inst->mWave);
    alOut(c + alChar,inst->cChar);
    alOut(c + alScale,inst->cScale);
    alOut(c + alAttack,inst->cAttack);
    alOut(c + alSus,inst->cSus);
    alOut(c + alWave,inst->cWave);

    // Note: Switch commenting on these lines for old MUSE compatibility
//    alOutInIRQ(alFeedCon,inst->nConn);
    alOut(alFeedCon,0);
}

///////////////////////////////////////////////////////////////////////////
//
//      SDL_ALPlaySound() - Plays the specified sound on the AdLib card
//
///////////////////////////////////////////////////////////////////////////
static void
SDL_ALPlaySound(AdLibSound *sound)
{
    Instrument      *inst;
    byte            *data;

    SDL_ALStopSound();

    // [DenisBelmondo] backport ecwolf/k1n9_duk3 fixes
    LOCK();

    alLengthLeft = sound->common.length;
    data = sound->data;
    alBlock = ((sound->block & 7) << 2) | 0x20;
    inst = &sound->inst;

    if (!(inst->mSus | inst->cSus))
    {
        Quit("SDL_ALPlaySound() - Bad instrument");
    }

    SDL_AlSetFXInst(inst);
    alSound = (byte *)data;

    UNLOCK();
}

///////////////////////////////////////////////////////////////////////////
//
//      SDL_ShutAL() - Shuts down the AdLib card for sound effects
//
///////////////////////////////////////////////////////////////////////////
static void
SDL_ShutAL(void)
{
    // [DenisBelmondo] backport ecwolf/k1n9_duk3 fixes
    LOCK();

    alSound = 0;
    alOut(alEffects,0);
    alOut(alFreqH + 0,0);
    SDL_AlSetFXInst(&alZeroInst);

    UNLOCK();
}

///////////////////////////////////////////////////////////////////////////
//
//      SDL_StartAL() - Starts up the AdLib card for sound effects
//
///////////////////////////////////////////////////////////////////////////
static void
SDL_StartAL(void)
{
    alOut(alEffects, 0);
    SDL_AlSetFXInst(&alZeroInst);
}

////////////////////////////////////////////////////////////////////////////
//
//      SDL_ShutDevice() - turns off whatever device was being used for sound fx
//
////////////////////////////////////////////////////////////////////////////
static void
SDL_ShutDevice(void)
{
    switch (SoundMode)
    {
        case sdm_PC:
            SDL_ShutPC();
            break;
        case sdm_AdLib:
            SDL_ShutAL();
            break;
        default:
            break;
    }
    SoundMode = sdm_Off;
}

///////////////////////////////////////////////////////////////////////////
//
//      SDL_StartDevice() - turns on whatever device is to be used for sound fx
//
///////////////////////////////////////////////////////////////////////////
static void
SDL_StartDevice(void)
{
    switch (SoundMode)
    {
        case sdm_AdLib:
            SDL_StartAL();
            break;
        default:
            break;
    }
    SoundNumber = (soundnames) 0;
    SoundPriority = 0;
}

//      Public routines

///////////////////////////////////////////////////////////////////////////
//
//      SD_SetSoundMode() - Sets which sound hardware to use for sound effects
//
///////////////////////////////////////////////////////////////////////////
boolean
SD_SetSoundMode(SDMode mode)
{
    boolean result = false;
    word    tableoffset;

    SD_StopSound();

    if ((mode == sdm_AdLib) && !AdLibPresent)
        mode = sdm_PC;

    switch (mode)
    {
        case sdm_Off:
            tableoffset = STARTADLIBSOUNDS;
            result = true;
            break;
        case sdm_PC:
            tableoffset = STARTPCSOUNDS;
            result = true;
            break;
        case sdm_AdLib:
            tableoffset = STARTADLIBSOUNDS;
            if (AdLibPresent)
                result = true;
            break;
        default:
            Quit("SD_SetSoundMode: Invalid sound mode %i", mode);
            return false;
    }
    SoundTable = &audiosegs[tableoffset];

    if (result && (mode != SoundMode))
    {
        SDL_ShutDevice();
        SoundMode = mode;
        SDL_StartDevice();
    }

    return(result);
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_SetMusicMode() - sets the device to use for background music
//
///////////////////////////////////////////////////////////////////////////
boolean
SD_SetMusicMode(SMMode mode)
{
    boolean result = false;

    SD_FadeOutMusic();
    while (SD_MusicPlaying())
        SDL_Delay(5);

    switch (mode)
    {
        case smm_Off:
            result = true;
            break;
        case smm_AdLib:
            if (AdLibPresent)
                result = true;
            break;
    }

    if (result)
        MusicMode = mode;

    return(result);
}

// ---- core 1: a tick's worth of everything ----

static int32_t oplbuf[TICK_FRAMES];
static uint32_t mixbuf[TICK_FRAMES + 1];   // [0]: the last tick's last frame

static inline int clamp16(int v) { return __builtin_arm_ssat(v, 16); }

static void __not_in_flash_func(MusicTick)(void)
{
    static int soundTimeCounter = 5;

    if(!--soundTimeCounter)
    {
        soundTimeCounter = 5;

        if(alSound)
        {
            if(*alSound)
            {
                alOut(alFreqL, *alSound);
                alOut(alFreqH, alBlock);
            } else alOut(alFreqH, 0);
            alSound++;
            if (!(--alLengthLeft))
            {
                alSound = 0;
                SoundPriority=0;
                alOut(alFreqH, 0);
            }
        }
    }
    if(sqActive)
    {
        do
        {
            if(sqHackTime > alTimeCount) break;
            sqHackTime = alTimeCount + *(sqHackPtr+1);
            alOut(*(byte *) sqHackPtr, *(((byte *) sqHackPtr)+1));
            sqHackPtr += 2;
            sqHackLen -= 4;
        }
        while(sqHackLen>0);
        alTimeCount++;
        if(sqHackLen <= 0)
        {
            sqHackPtr = sqHack;
            sqHackLen = sqHackSeqLen;
            sqHackTime = 0;
            alTimeCount = 0;
        }
    }
}

// The PC speaker: a square wave whose pitch changes at 140 Hz
#define SQUARE_WAVE_AMP 0x2000

static void __not_in_flash_func(MixSpeaker)(uint32_t *out)
{
    static int ticks_left;
    static uint32_t phase, step;

    if (!ticks_left)
    {
        ticks_left = 5;
        step = 0;
        if (pcSound)
        {
            if (*pcSound)
                step = (uint32_t) (((uint64_t) (1193180 / (*pcSound * 60)) << 32) / RATE);
            pcSound++;
            if (!--pcLengthLeft)
            {
                pcSound = 0;
                SoundNumber = (soundnames) 0;
                SoundPriority = 0;
            }
        }
    }
    ticks_left--;
    if (!step)
        return;

    for (int j = 0; j < TICK_FRAMES; j++, phase += step)
    {
        const int v = (phase >> 31 ? SQUARE_WAVE_AMP : -SQUARE_WAVE_AMP) * wolf_cfg.fx_volume / 10;
        const int l = clamp16((int16_t) out[j] + v), r = clamp16((int16_t) (out[j] >> 16) + v);
        out[j] = (uint16_t) l | (uint32_t) r << 16;
    }
}

static void __not_in_flash_func(MixDigi)(uint32_t *out)
{
    static const uint32_t step = (uint32_t) (((uint64_t) ORIGSAMPLERATE << 16) / RATE);

    for (int i = 0; i < NUM_DIGI_CHANNELS; i++)
    {
        digichannel *const ch = &digichannels[i];
        const byte *p = ch->data;
        if (!p)
            continue;

        p += ch->pos;
        const byte *const last = ch->data + ch->len - 1;
        uint32_t frac = ch->frac;
        const int left = ch->left * wolf_cfg.fx_volume / 10, right = ch->right * wolf_cfg.fx_volume / 10;
        int s0 = p[0] - 128, s1 = p[1] - 128;
        bool ended = false;

        for (int j = 0; j < TICK_FRAMES; j++)
        {
            const int v = s0 * 256 + ((s1 - s0) * (int) (frac >> 8));     // 16 bits
            const int l = clamp16((int16_t) out[j] + ((v * left) >> 8));
            const int r = clamp16((int16_t) (out[j] >> 16) + ((v * right) >> 8));
            out[j] = (uint16_t) l | (uint32_t) r << 16;
            frac += step;
            if (frac >> 16)
            {
                frac &= 0xffff;
                if (++p >= last)
                {
                    ended = true;
                    break;
                }
                s0 = s1;
                s1 = p[1] - 128;
            }
        }

        ch->pos = (uint32_t) (p - ch->data);
        ch->frac = frac;
        if (ended)
            HaltDigiChannel(i);
    }
}

// Core 1 between the picture's interrupts (wolf_video.c)
static void __not_in_flash_func(SoundWork)(void)
{
    if (!sound_open || frank_audio_free() < FRANK_AUDIO_RING - AHEAD)
        return;

    uint32_t *const out = mixbuf + 1;
    const uint32_t before = out[TICK_FRAMES - 1];

    if (sound_paused || !SD_Started)
        memset(out, 0, sizeof(mixbuf) - 4);
    else
    {
        LOCK();
        MusicTick();
        OPL_calc_buffer_stereo(opl, oplbuf, TICK_FRAMES);
        const int gain = OPL_GAIN * wolf_cfg.music_volume / 10;
        for (int j = 0; j < TICK_FRAMES; j++)
        {
            const uint32_t v = (uint16_t) clamp16(((int16_t) oplbuf[j] * gain) >> 8);
            out[j] = v | v << 16;
        }
        MixDigi(out);
        MixSpeaker(out);
        UNLOCK();
    }

    if (!sound_hdmi)
    {
        frank_audio_write(out, TICK_FRAMES);
        return;
    }

    // HDMI's 44.1 kHz, a line between each two frames
    static uint32_t at;      // 16.16 from mixbuf[0]
    uint32_t res[TICK_FRAMES];
    unsigned n = 0;
    mixbuf[0] = before;
    while (at < (uint32_t) TICK_FRAMES << 16)
    {
        const uint32_t a = mixbuf[at >> 16], b = mixbuf[(at >> 16) + 1];
        const int f = (at & 0xffff) >> 2;
        const int l = (int16_t) a + ((((int16_t) b - (int16_t) a) * f) >> 14);
        const int r = (int16_t) (a >> 16) + ((((int16_t) (b >> 16) - (int16_t) (a >> 16)) * f) >> 14);
        res[n++] = (uint16_t) l | (uint32_t) r << 16;
        at += (uint32_t) (((uint64_t) RATE << 16) / HDMI_RATE);
    }
    at -= (uint32_t) TICK_FRAMES << 16;
    frank_audio_write(res, n);
}

// ---- the output ----

static int audio_out = -1, opened_for = -1;

static int OpenOutput(bool again)
{
    int (*const open)(frank_audio_out_t, uint32_t) = again ? frank_audio_switch : frank_audio_init;
    static const frank_audio_out_t pick[WOLF_AUDIO_COUNT] = {
        FRANK_AUDIO_AUTO, FRANK_AUDIO_HDMI, FRANK_AUDIO_SPEAKER, FRANK_AUDIO_HEADPHONES, FRANK_AUDIO_HAT };
    const frank_audio_out_t want = pick[wolf_cfg.audio < WOLF_AUDIO_COUNT ? wolf_cfg.audio : 0];
    int out = -1;

    if (want == FRANK_AUDIO_HDMI)
    {
#if !FRANK_VIDEO_OUT_VGA && !FRANK_VIDEO_OUT_COMPOSITE && !FRANK_VIDEO_OUT_CVBS
        out = open(FRANK_AUDIO_HDMI, HDMI_RATE);
#endif
    }
    else if (want != FRANK_AUDIO_AUTO && frank_audio_available(want))
        out = open(want, RATE);
    if (out < 0)
        out = open(FRANK_AUDIO_AUTO, RATE);
#if FRANK_VIDEO_OUT_VGA || FRANK_VIDEO_OUT_COMPOSITE || FRANK_VIDEO_OUT_CVBS
    if (out == FRANK_AUDIO_HDMI) out = -1;  // nothing carries it
#endif
    sound_hdmi = out == FRANK_AUDIO_HDMI;
    opened_for = wolf_cfg.audio;
    printf("sound: %s\n", out >= 0 ? frank_audio_name() : "no output");
    return out;
}

void wolf_sound_pause(bool on)
{
    LOCK();
    sound_paused = on;
    UNLOCK();
}

void wolf_sound_reopen(void)
{
    if (audio_out < 0 || opened_for == wolf_cfg.audio)
        return;
    sound_open = false;
    sleep_ms(5);        // core 1 out of SoundWork
    audio_out = OpenOutput(true);
    sound_open = audio_out >= 0;
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_Startup() - starts up the Sound Mgr
//
///////////////////////////////////////////////////////////////////////////
void
SD_Startup(void)
{
    if (SD_Started)
        return;

    opl = OPL_new(3579545, RATE);
    CHECKMALLOCRESULT(opl);
    OPL_reset(opl);
    alOut(1, 0x20);     // the wave forms

    AdLibPresent = true;
    SoundBlasterPresent = true;

    alTimeCount = 0;

    SD_SetSoundMode(sdm_Off);
    SD_SetMusicMode(smm_Off);

    SDL_SetupDigi();

    SD_Started = true;
    audio_out = OpenOutput(false);
    sound_open = audio_out >= 0;
    video_core1_work = SoundWork;
}

void
SD_Shutdown(void)
{
    if (!SD_Started)
        return;

    SD_MusicOff();
    SD_StopSound();
    SD_Started = false;
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_PositionSound() - Sets up a stereo imaging location for the next
//              sound to be played. Each channel ranges from 0 to 15.
//
///////////////////////////////////////////////////////////////////////////
void
SD_PositionSound(int leftvol,int rightvol)
{
    LeftPosition = leftvol;
    RightPosition = rightvol;
    nextsoundpos = true;
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_PlaySound() - plays the specified sound on the appropriate hardware
//
///////////////////////////////////////////////////////////////////////////
boolean
SD_PlaySound(soundnames sound)
{
    boolean         ispos;
    SoundCommon     *s;
    int             lp,rp;

    lp = LeftPosition;
    rp = RightPosition;
    LeftPosition = 0;
    RightPosition = 0;

    ispos = nextsoundpos;
    nextsoundpos = false;

    if (sound == (soundnames)-1 || (DigiMode == sds_Off && SoundMode == sdm_Off))
        return 0;

    void *p = SoundTable[sound];
    s = (SoundCommon *) p;

    if ((SoundMode != sdm_Off) && !s)
            Quit("SD_PlaySound() - Uncached sound");

    if ((DigiMode != sds_Off) && (DigiMap[sound] != -1))
    {
        if ((DigiMode == sds_PC) && (SoundMode == sdm_PC))
        {
            if (s->priority < SoundPriority)
                return 0;

            SDL_PCStopSound();

            SD_PlayDigitized(DigiMap[sound],lp,rp);
            SoundPositioned = ispos;
            SoundNumber = sound;
            SoundPriority = s->priority;
        }
        else
        {
#ifdef NOTYET
            if (s->priority < DigiPriority)
                return(false);
#endif

            int channel = SD_PlayDigitized(DigiMap[sound], lp, rp);
            SoundPositioned = ispos;
            DigiNumber = sound;
            DigiPriority = s->priority;
            return channel + 1;
        }

        return(true);
    }

    if (SoundMode == sdm_Off)
        return 0;

    if (!s->length)
        Quit("SD_PlaySound() - Zero length sound");
    if (s->priority < SoundPriority)
        return 0;

    switch (SoundMode)
    {
        case sdm_PC:
            SDL_PCPlaySound((PCSound *)s);
            break;
        case sdm_AdLib:
            SDL_ALPlaySound((AdLibSound *)s);
            break;
        default:
            break;
    }

    SoundNumber = sound;
    SoundPriority = s->priority;

    return 0;
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_SoundPlaying() - returns the sound number that's playing, or 0 if
//              no sound is playing
//
///////////////////////////////////////////////////////////////////////////
word
SD_SoundPlaying(void)
{
    boolean result = false;

    switch (SoundMode)
    {
        case sdm_PC:
            result = pcSound? true : false;
            break;
        case sdm_AdLib:
            result = alSound? true : false;
            break;
        default:
            break;
    }

    if (result)
        return(SoundNumber);
    else
        return(false);
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_StopSound() - if a sound is playing, stops it
//
///////////////////////////////////////////////////////////////////////////
void
SD_StopSound(void)
{
    if (DigiPlaying)
        SD_StopDigitized();

    switch (SoundMode)
    {
        case sdm_PC:
            SDL_PCStopSound();
            break;
        case sdm_AdLib:
            SDL_ALStopSound();
            break;
        default:
            break;
    }

    SoundPositioned = false;

    SDL_SoundFinished();
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_WaitSoundDone() - waits until the current sound is done playing
//
///////////////////////////////////////////////////////////////////////////
void
SD_WaitSoundDone(void)
{
    while (sound_open && SD_SoundPlaying())
        SDL_Delay(5);
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_MusicOn() - turns on the sequencer
//
///////////////////////////////////////////////////////////////////////////
void
SD_MusicOn(void)
{
    sqActive = true;
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_MusicOff() - turns off the sequencer and any playing notes
//      returns the last music offset for music continue
//
///////////////////////////////////////////////////////////////////////////
int
SD_MusicOff(void)
{
    word    i;

    // [DenisBelmondo] backport ecwolf/k1n9_duk3 fixes
    LOCK();

    sqActive = false;
    switch (MusicMode)
    {
        case smm_AdLib:
            alOut(alEffects, 0);
            for (i = 0;i < sqMaxTracks;i++)
                alOut(alFreqH + i + 1, 0);
            break;
        default:
            break;
    }

    UNLOCK();

    return (int) (sqHackPtr-sqHack);
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_StartMusic() - starts playing the music pointed to
//
///////////////////////////////////////////////////////////////////////////
void
SD_StartMusic(int chunk)
{
    SD_MusicOff();

    if (MusicMode == smm_AdLib)
    {
        // [DenisBelmondo] backport ecwolf/k1n9_duk3 fixes
        LOCK();

        int32_t chunkLen = CA_CacheAudioChunk(chunk);
        sqHack = (word *)(void *) audiosegs[chunk];     // alignment is correct
        if(*sqHack == 0) sqHackLen = sqHackSeqLen = chunkLen;
        else sqHackLen = sqHackSeqLen = *sqHack++;
        sqHackPtr = sqHack;
        sqHackTime = 0;
        alTimeCount = 0;
        SD_MusicOn();

        UNLOCK();
    }
}

void
SD_ContinueMusic(int chunk, int startoffs)
{
    SD_MusicOff();

    if (MusicMode == smm_AdLib)
    {
        // [DenisBelmondo] backport ecwolf/k1n9_duk3 fixes
        LOCK();

        int32_t chunkLen = CA_CacheAudioChunk(chunk);
        sqHack = (word *)(void *) audiosegs[chunk];     // alignment is correct
        if(*sqHack == 0) sqHackLen = sqHackSeqLen = chunkLen;
        else sqHackLen = sqHackSeqLen = *sqHack++;
        sqHackPtr = sqHack;

        if(startoffs >= sqHackLen)
        {
            Quit("SD_StartMusic: Illegal startoffs provided!");
        }

        // fast forward to correct position
        // (needed to reconstruct the instruments)

        for(int i = 0; i < startoffs; i += 2)
        {
            byte reg = *(byte *)sqHackPtr;
            byte val = *(((byte *)sqHackPtr) + 1);
            if(reg >= 0xb1 && reg <= 0xb8) val &= 0xdf;           // disable play note flag
            else if(reg == 0xbd) val &= 0xe0;                     // disable drum flags

            alOut(reg,val);
            sqHackPtr += 2;
            sqHackLen -= 4;
        }
        sqHackTime = 0;
        alTimeCount = 0;

        SD_MusicOn();

        UNLOCK();
    }
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_FadeOutMusic() - starts fading out the music. Call SD_MusicPlaying()
//              to see if the fadeout is complete
//
///////////////////////////////////////////////////////////////////////////
void
SD_FadeOutMusic(void)
{
    switch (MusicMode)
    {
        case smm_AdLib:
            // DEBUG - quick hack to turn the music off
            SD_MusicOff();
            break;
        default:
            break;
    }
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_MusicPlaying() - returns true if music is currently playing, false if
//              not
//
///////////////////////////////////////////////////////////////////////////
boolean
SD_MusicPlaying(void)
{
    boolean result;

    switch (MusicMode)
    {
        case smm_AdLib:
            result = sqActive;
            break;
        default:
            result = false;
            break;
    }

    return(result);
}
