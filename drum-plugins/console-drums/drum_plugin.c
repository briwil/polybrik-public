/*
 * Console Drums: the kick and snare, as a .psyn synth plugin. GPL-3.0, like the engine it links with.
 * The sound engine comes from briwil/console-mpc (console/pi-app/drums); see README.md.
 * A D (any octave) plays the snare; every other note plays the kick (drum voice 0).
 * The engine keeps its voices in globals, so there is one plugin voice, holding both drums.
 */
#include <psyn/psyn_plugin.h>
#include "console_drums.c"

static const PsynHostApi *g_host;

/* knob -> the engine's parameter number, name, and the engine's own 0..127 scale */
static const struct { const char *name; uint8_t id; } KNOBS[] = {
	{"Tune", 8},        {"Attack", 49},     {"Decay", 50},      {"Slope", 62},
	{"Pitch Decay", 70},{"Pitch Amount", 74},{"Pitch Slope", 78},{"Volume", 88},
	{"Wave", 1},        {"FM Amount", 82},  {"FM Freq", 83},    {"Click Volume", 197},
	{"Click Type", 203},{"Cutoff", 37},     {"Resonance", 43},  {"Drive", 102},
	/* snare */
	{"Tune", 14},       {"Attack", 55},     {"Decay", 56},      {"Slope", 65},
	{"Pitch Decay", 73},{"Pitch Amount", 77},{"Pitch Slope", 81},{"Volume", 91},
	{"Wave", 4},        {"Noise Freq", 27}, {"Noise Mix", 28},  {"Noise Decay", NOISE_DECAY},
	{"Click Volume", 200},{"Click Type", 206},{"Cutoff", 40},   {"Resonance", 46},
	{"Drive", 105},
};
#define KICK_KNOBS 16
#define KNOB_COUNT ((int)(sizeof(KNOBS) / sizeof(KNOBS[0])))

typedef struct {
	const void *patch;
	int sent[KNOB_COUNT];
	int note, velocity, on, snare_on, quiet, snare_quiet;
} Kick;

static int engine_ready;

static void start_engine(void)
{
	if (engine_ready) return;
	drums_init();
	engine_ready = 1;
}

static void create_metadata(const void *patch, void *mb)
{
	(void)patch;
	start_engine();
	g_host->meta_set_info(mb, 1, true, false, 1);
	g_host->meta_set_param_count(mb, KNOB_COUNT);
	PsynLayoutElement elems[KNOB_COUNT];
	for (int i = 0; i < KNOB_COUNT; i++) {
		int v = drums_get_param(KNOBS[i].id);
		PsynParamDesc d = {KNOBS[i].name, (float)v, 0.0f, 127.0f, 1, 0, 0, 0, 0xFF, 0, 0};
		if (KNOBS[i].id == 1 || KNOBS[i].id == 4) d.max_value = 5.0f;    /* basic waveforms */
		if (KNOBS[i].id == 203 || KNOBS[i].id == 206) d.max_value = 13.0f; /* built-in clicks */
		g_host->meta_set_param(mb, i, &d);
		elems[i] = (PsynLayoutElement){1, 0, (int16_t)i};
	}
	g_host->meta_add_flat_section(mb, "Kick", "Kick", elems, KICK_KNOBS);
	g_host->meta_add_flat_section(mb, "Snare", "Snare", elems + KICK_KNOBS, KNOB_COUNT - KICK_KNOBS);
}

static int format_param(const void *patch, int id, float value, char *out, int len)
{
	(void)patch; (void)id;
	int v = (int)(value + 0.5f), n = 0;
	char tmp[4];
	if (!out || len < 4) return 0;
	do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 3);
	for (int i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
	out[n] = '\0';
	return n;
}

static void *create_voice(int idx)
{
	(void)idx;
	start_engine();
	Kick *k = g_host->slot_alloc(sizeof(Kick), 8);
	if (k) {
		memset(k, 0, sizeof(*k));
		k->note = -1;
		for (int i = 0; i < KNOB_COUNT; i++) k->sent[i] = -1;
	}
	return k;
}
static void destroy_voice(void *v) { if (v) g_host->slot_free(v); }
static void set_patch(void *v, void *patch) { ((Kick *)v)->patch = patch; }

/* hand any knob that moved to the engine */
static void sync_knobs(Kick *k)
{
	if (!k->patch) return;
	for (int i = 0; i < KNOB_COUNT; i++) {
		float f;
		if (!g_host->patch_get_param_final_value(k->patch, i, &f)) continue;
		int v = (int)(f + 0.5f);
		if (v != k->sent[i]) {
			drums_set_param(KNOBS[i].id, v);
			k->sent[i] = v;
		}
	}
}

static void on_midi(void *voice, const PsynVoiceContext *ctx, const PsynMidiEvent *e)
{
	(void)ctx;
	Kick *k = voice;
	if (e->type != PSYN_MIDI_NOTE_ON || !e->data2) return;   /* drums ring out by themselves */
	sync_knobs(k);
	k->note = e->data1;
	k->velocity = e->data2;
	if (e->data1 % 12 == 2) {               /* D */
		k->snare_on = 1;
		k->snare_quiet = 0;
		Snare_trigger((uint8_t)e->data2, 60); /* 60: the kit's own pitch */
	} else {
		k->on = 1;
		k->quiet = 0;
		Drum_trigger(0, (uint8_t)e->data2, (uint8_t)e->data1);
	}
}
static void on_param(void *v, int id, bool has, float value) { (void)v; (void)id; (void)has; (void)value; }

/* add one engine block to the output; returns 1 while the drum is still sounding */
static int mix_block(float *l, float *r, const int16_t *buf, int *quiet)
{
	int peak = 0;
	for (int i = 0; i < BLOCK; i++) {
		int s = buf[i];
		if (s > peak) peak = s;
		if (-s > peak) peak = -s;
		l[i] += s / 32768.0f;
		r[i] = l[i];
	}
	*quiet = peak < 8 ? *quiet + 1 : 0;
	return *quiet <= 128;
}

static void render(void *voice, const PsynVoiceContext *ctx, float *l, float *r, float *const *aux, int naux)
{
	(void)aux; (void)naux;
	Kick *k = voice;
	/* PolyBrik does not clear the buffer before a synth renders, so start it from silence */
	memset(l, 0, g_host->block_size * sizeof(float));
	memset(r, 0, g_host->block_size * sizeof(float));
	if (!k->on && !k->snare_on) return;
	console_bpm = (uint16_t)ctx->tempo;
	sync_knobs(k);
	for (uint32_t done = 0; done + BLOCK <= g_host->block_size; done += BLOCK) {
		modNode_resetTargets();
		modNode_reassignVeloMod();
		if (k->on) {
			lfo_dispatchNextValue(&voiceArray[0].lfo);
			SVF_recalcFreq(&voiceArray[0].filter);
			calcDrumVoiceAsync(0);
			calcDrumVoiceSyncBlock(0, blockBuf[0], BLOCK);
			k->on = mix_block(l + done, r + done, blockBuf[0], &k->quiet);
		}
		if (k->snare_on) {
			lfo_dispatchNextValue(&snareVoice.lfo);
			SVF_recalcFreq(&snareVoice.filter);
			Snare_calcAsync();
			Snare_calcSyncBlock(blockBuf[3], BLOCK);
			k->snare_on = mix_block(l + done, r + done, blockBuf[3], &k->snare_quiet);
		}
		systick_ticks += 1;
	}
}

static void post(void *v, const PsynVoiceContext *c, float *l, float *r) { (void)v; (void)c; (void)l; (void)r; }
static void graph(void *v, float *p, int n) { (void)v; for (int i = 0; i < n; i++) p[i] = 0.0f; }
static bool is_active(void *v) { Kick *k = v; return k->on || k->snare_on; }
static bool handles_note(void *v, uint8_t n) { Kick *k = v; return (k->on || k->snare_on) && k->note == n; }
static bool handles_any(void *v) { return is_active(v); }
static int last_note(void *v) { return ((Kick *)v)->note; }
static bool velocity(void *v, float *out) { Kick *k = v; if (!k->on && !k->snare_on) return false; *out = k->velocity / 127.0f; return true; }
static void clear_notes(void *v) { (void)v; }
static void reset(void *v) { Kick *k = v; k->on = k->snare_on = 0; }

static const PsynPluginApi API = {
	create_metadata, format_param, create_voice, destroy_voice, set_patch, on_midi, on_param, render,
	post, graph, is_active, handles_note, handles_any, last_note, velocity, clear_notes, reset, NULL, NULL,
};

const PsynPluginApi *psyn_plugin_entry(const PsynHostApi *host)
{
	g_host = host;
	return &API;
}
