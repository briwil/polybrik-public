/*
 * Console Drums: the kick, as a .psyn synth plugin. GPL-3.0, like the engine it links with.
 * The sound engine comes from briwil/console-mpc (console/pi-app/drums); see README.md.
 * Only drum voice 0 is played. The engine keeps its voices in globals, so it is one-voice only.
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
};
#define KNOB_COUNT ((int)(sizeof(KNOBS) / sizeof(KNOBS[0])))

typedef struct {
	const void *patch;
	int sent[KNOB_COUNT];
	int note, velocity, quiet, on;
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
		if (KNOBS[i].id == 1) d.max_value = 5.0f;    /* basic waveforms */
		if (KNOBS[i].id == 203) d.max_value = 13.0f; /* built-in clicks */
		g_host->meta_set_param(mb, i, &d);
		elems[i] = (PsynLayoutElement){1, 0, (int16_t)i};
	}
	g_host->meta_add_flat_section(mb, "Kick", "Kick", elems, KNOB_COUNT);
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
	k->on = 1;
	k->quiet = 0;
	Drum_trigger(0, (uint8_t)e->data2, (uint8_t)e->data1);
}
static void on_param(void *v, int id, bool has, float value) { (void)v; (void)id; (void)has; (void)value; }

static void render(void *voice, const PsynVoiceContext *ctx, float *l, float *r, float *const *aux, int naux)
{
	(void)aux; (void)naux;
	Kick *k = voice;
	/* PolyBrik does not clear the buffer before a synth renders, so write over it, never add to it */
	memset(l, 0, g_host->block_size * sizeof(float));
	memset(r, 0, g_host->block_size * sizeof(float));
	if (!k->on) return;
	console_bpm = (uint16_t)ctx->tempo;
	sync_knobs(k);
	int peak = 0;
	for (uint32_t done = 0; done + BLOCK <= g_host->block_size; done += BLOCK) {
		modNode_resetTargets();
		modNode_reassignVeloMod();
		lfo_dispatchNextValue(&voiceArray[0].lfo);
		SVF_recalcFreq(&voiceArray[0].filter);
		calcDrumVoiceAsync(0);
		calcDrumVoiceSyncBlock(0, blockBuf[0], BLOCK);
		systick_ticks += 1;
		for (int i = 0; i < BLOCK; i++) {
			int s = blockBuf[0][i];
			if (s > peak) peak = s;
			if (-s > peak) peak = -s;
			l[done + i] = r[done + i] = s / 32768.0f;
		}
	}
	k->quiet = peak < 8 ? k->quiet + 1 : 0;
	if (k->quiet > 64) k->on = 0;
}

static void post(void *v, const PsynVoiceContext *c, float *l, float *r) { (void)v; (void)c; (void)l; (void)r; }
static void graph(void *v, float *p, int n) { (void)v; for (int i = 0; i < n; i++) p[i] = 0.0f; }
static bool is_active(void *v) { return ((Kick *)v)->on; }
static bool handles_note(void *v, uint8_t n) { Kick *k = v; return k->on && k->note == n; }
static bool handles_any(void *v) { return ((Kick *)v)->on; }
static int last_note(void *v) { return ((Kick *)v)->note; }
static bool velocity(void *v, float *out) { Kick *k = v; if (!k->on) return false; *out = k->velocity / 127.0f; return true; }
static void clear_notes(void *v) { (void)v; }
static void reset(void *v) { ((Kick *)v)->on = 0; }

static const PsynPluginApi API = {
	create_metadata, format_param, create_voice, destroy_voice, set_patch, on_midi, on_param, render,
	post, graph, is_active, handles_note, handles_any, last_note, velocity, clear_notes, reset, NULL, NULL,
};

const PsynPluginApi *psyn_plugin_entry(const PsynHostApi *host)
{
	g_host = host;
	return &API;
}
