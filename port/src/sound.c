#include "sound.h"
#include "host.h"

#include <math.h>
#include <windows.h>
#include <mmsystem.h>

#define RATE 44100
#define BLOCK 512
#define BLOCKS 6
#define NOTES 1024
#define LAG 0.015 /* the sound is prepared this long after the emulated clock, so that every note is known */

typedef struct { double start, on, end, freq; } Note;

static Note notes[NOTES];
static int first, count;
static CRITICAL_SECTION lock;
static HWAVEOUT out;
static HANDLE wake, thread;
static volatile LONG stop;
static WAVEHDR head[BLOCKS];
static short data[BLOCKS][BLOCK];

static void drop_ended(double now)
{
    while (count && notes[first].end <= now) { first = (first + 1) % NOTES; count--; }
}

static void render(short *buf, double *pos)
{
    static double phase;
    static float level;
    double now = host_time() - LAG;
    if (fabs(*pos - now) > 0.08) *pos = now;
    float amp = 9000.0f * (float)settings.volume / 100.0f;
    EnterCriticalSection(&lock);
    int i = 0;
    for (int n = 0; n < BLOCK; n++, *pos += 1.0 / RATE) {
        float target = 0;
        while (i < count && notes[(first + i) % NOTES].end <= *pos) i++;
        if (i < count) {
            const Note *t = &notes[(first + i) % NOTES];
            if (*pos >= t->start && *pos < t->on && t->freq > 0) {
                /* Above 10 kHz the original speaker is all but silent; a square wave here would alias. */
                phase += t->freq / RATE;
                phase -= floor(phase);
                if (t->freq < 10000) target = phase < 0.5 ? amp : -amp;
            }
        }
        level += (target - level) * 0.35f; /* the cone of the speaker rounds the square wave */
        buf[n] = (short)level;
    }
    drop_ended(*pos - 0.1);
    LeaveCriticalSection(&lock);
}

static DWORD WINAPI player(void *unused)
{
    double pos = 0;
    (void)unused;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    while (!stop) {
        for (int i = 0; i < BLOCKS; i++)
            if (head[i].dwFlags & WHDR_DONE) {
                render(data[i], &pos);
                head[i].dwFlags &= ~WHDR_DONE;
                waveOutWrite(out, &head[i], sizeof head[i]);
            }
        WaitForSingleObject(wake, 50);
    }
    return 0;
}

void sound_init(int silent)
{
    InitializeCriticalSection(&lock);
    if (silent) return;
    WAVEFORMATEX f = { WAVE_FORMAT_PCM, 1, RATE, RATE * 2, 2, 16, 0 };
    wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (waveOutOpen(&out, WAVE_MAPPER, &f, (DWORD_PTR)wake, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        host_log("no sound device");
        out = NULL;
        return;
    }
    for (int i = 0; i < BLOCKS; i++) {
        head[i].lpData = (LPSTR)data[i];
        head[i].dwBufferLength = sizeof data[i];
        waveOutPrepareHeader(out, &head[i], sizeof head[i]);
        head[i].dwFlags |= WHDR_DONE;
    }
    thread = CreateThread(NULL, 0, player, NULL, 0, NULL);
}

void sound_shutdown(void)
{
    if (!out) return;
    stop = 1;
    SetEvent(wake);
    WaitForSingleObject(thread, 1000);
    waveOutReset(out);
    for (int i = 0; i < BLOCKS; i++) waveOutUnprepareHeader(out, &head[i], sizeof head[i]);
    waveOutClose(out);
}

double sound_end(void)
{
    double now = host_time();
    EnterCriticalSection(&lock);
    double end = count ? notes[(first + count - 1) % NOTES].end : now;
    LeaveCriticalSection(&lock);
    return end > now ? end : now;
}

int sound_waiting(void)
{
    double now = host_time();
    int n = 0;
    EnterCriticalSection(&lock);
    for (int i = 0; i < count; i++) n += notes[(first + i) % NOTES].end > now;
    LeaveCriticalSection(&lock);
    return n;
}

void sound_add(double freq, double on, double total)
{
    double start = sound_end();
    if (freq > 0) freq = 1193182.0 / floor(1193182.0 / freq); /* the timer chip divides its clock by a whole number */
    EnterCriticalSection(&lock);
    if (!out) drop_ended(host_time());
    if (count < NOTES) {
        Note *t = &notes[(first + count++) % NOTES];
        t->start = start;
        t->on = start + on;
        t->end = start + total;
        t->freq = freq;
    }
    LeaveCriticalSection(&lock);
}

void sound_stop(void)
{
    EnterCriticalSection(&lock);
    count = 0;
    LeaveCriticalSection(&lock);
}
