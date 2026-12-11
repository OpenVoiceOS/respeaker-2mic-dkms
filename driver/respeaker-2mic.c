// SPDX-License-Identifier: MIT OR GPL-2.0-only
/*
 * Seeed ReSpeaker 2-Mic Pi HAT: the 3 APA102 RGB LEDs on SPI0 (MOSI, SCLK).
 *
 * Each LED is a multicolor LED class device (respeaker-2mic:rgb:ledN). A
 * pattern engine renders the 3 LEDs as a ring. The pattern sysfs files and
 * the pattern names are the same as in leds-sj201, aiy-patterns and
 * mark1-faceplate, so one PHAL plugin drives all of them.
 *
 * The module also sets the WM8960 card (wm8960soundcard) to fixed routing and
 * gain values when the card appears, and adds one "Master Playback Volume"
 * control that sets the speaker and headphone volumes together. With the codec
 * "Capture" volume, these are the two controls that a user changes.
 *
 * APA102 frame: 32 zero bits, then per LED 0b111 + 5-bit global brightness,
 * blue, green, red, then an end frame of at least LEDs / 2 one bits.
 */
#include <linux/cleanup.h>
#include <linux/ctype.h>
#include <linux/ktime.h>
#include <linux/led-class-multicolor.h>
#include <linux/leds.h>
#include <linux/math64.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/random.h>
#include <linux/spi/spi.h>
#include <linux/string.h>
#include <linux/workqueue.h>
#include <sound/control.h>
#include <sound/core.h>

#define RING			3
#define FRAME_BYTES		(4 + 4 * RING + 4)
#define PATTERN_FRAME_MS	40
#define PERIOD_MIN_MS		300
#define PERIOD_MAX_MS		20000
#define PERIOD_DEFAULT_MS	3000
#define PULSE_MIN_LEVEL		8
#define HUE_STEPS		1536	/* 6 segments of 256 */
#define STROBE_FLASH_MS		80
#define CANDLE_MIN		96
#define TWINKLE_RISE		48
#define TWINKLE_FALL		24
#define TWINKLE_ODDS		40

static bool boot_animation = true;
module_param(boot_animation, bool, 0444);
MODULE_PARM_DESC(boot_animation, "Breathe the LEDs from probe until userspace sets a pattern");
static uint boot_color = 0x001040;
module_param(boot_color, uint, 0444);
MODULE_PARM_DESC(boot_color, "Default pattern colour, 0xRRGGBB");

static char *card_id = "wm8960soundcard";
module_param(card_id, charp, 0444);
MODULE_PARM_DESC(card_id, "ALSA id of the codec card; empty to leave the audio alone");

#define AUDIO_POLL_MS		500
#define AUDIO_POLL_TRIES	120	/* the card can appear up to 60 s after the LEDs */

/* Fixed codec settings: speaker on the JST connector, both microphones through the boost mixer. */
static const struct {
	const char *name;
	long value;
} codec_defaults[] = {
	{ "Left Output Mixer PCM Playback Switch", 1 },
	{ "Right Output Mixer PCM Playback Switch", 1 },
	{ "Left Output Mixer Boost Bypass Switch", 0 },
	{ "Right Output Mixer Boost Bypass Switch", 0 },
	{ "Playback Volume", 230 },
	{ "Speaker Playback Volume", 110 },
	{ "Headphone Playback Volume", 110 },
	{ "Speaker AC Volume", 4 },
	{ "Speaker DC Volume", 4 },
	{ "Left Input Mixer Boost Switch", 1 },
	{ "Right Input Mixer Boost Switch", 1 },
	{ "Left Boost Mixer LINPUT1 Switch", 1 },
	{ "Right Boost Mixer RINPUT1 Switch", 1 },
	{ "Left Input Boost Mixer LINPUT1 Volume", 1 },
	{ "Right Input Boost Mixer RINPUT1 Volume", 1 },
	{ "Capture Switch", 1 },
	{ "Capture Volume", 30 },
	{ "ADC PCM Capture Volume", 195 },
	{ "ALC Function", 0 },
};

enum rs_pattern {
	PAT_OFF, PAT_SOLID, PAT_PULSE, PAT_SPIN, PAT_RAINBOW,
	PAT_BREATHE, PAT_HEARTBEAT, PAT_STROBE, PAT_COMET, PAT_BOUNCE, PAT_CHASE,
	PAT_DUAL_SPIN, PAT_WIPE, PAT_CANDLE, PAT_TWINKLE, PAT_RAINBOW_SPIN,
	PAT_GRADIENT, PAT_ALTERNATE, PAT_LEVEL, PAT_PROGRESS,
	PAT_COUNT
};

static const u8 spin_levels[RING] = { 255, 64, 12 };
static const u8 comet_levels[RING] = { 255, 128, 48 };

/* (1 - cos) / 2 rising from 0 to 255 */
static const u8 breathe_lut[64] = {
	0, 0, 1, 1, 3, 4, 6, 8, 10, 13, 16, 19, 22, 26, 30, 34,
	38, 43, 48, 53, 58, 64, 69, 75, 81, 87, 93, 99, 105, 112, 118, 124,
	131, 137, 143, 150, 156, 162, 168, 174, 180, 186, 191, 197, 202, 207, 212, 217,
	221, 225, 229, 233, 236, 239, 242, 245, 247, 249, 251, 252, 254, 254, 255, 255,
};

struct rs2;

struct rs_led {
	struct led_classdev_mc mc;
	struct mc_subled sub[3];
	struct rs2 *rs;
	int index;
};

struct rs2 {
	struct spi_device *spi;
	struct mutex lock;
	struct delayed_work pattern_work;
	struct rs_led leds[RING];
	enum rs_pattern pattern;
	u32 color;
	u32 color2;
	u32 brightness;		/* 0..255, scales every pattern */
	u32 value;		/* 0..100, read by level and progress */
	u32 period_ms;
	u32 ring[RING];		/* the rendered frame, 0xRRGGBB */
	u32 shown[RING];	/* the frame on the LEDs */
	bool shown_valid;
	u8 aux[RING];		/* candle and twinkle state */
	u8 rising;		/* twinkle: bit i set while LED i fades in */
	ktime_t pattern_start;
	u8 buf[FRAME_BYTES];
	struct delayed_work audio_work;
	int audio_tries;
	int card_number;	/* -1 until the card is set up */
	struct snd_kcontrol *master;
};

struct rs_pattern_desc {
	const char *name;
	void (*render)(struct rs2 *rs, u32 t, u32 period);
	bool animated;
};

static u32 rs_scale(u32 rgb, u32 level)
{
	u32 out = 0;

	for (int shift = 16; shift >= 0; shift -= 8)
		out |= (((rgb >> shift) & 0xff) * level / 255) << shift;
	return out;
}

/* Weight 0 gives a, 255 gives b. */
static u32 rs_blend(u32 a, u32 b, u32 w)
{
	u32 out = 0;

	for (int shift = 16; shift >= 0; shift -= 8) {
		u32 ca = (a >> shift) & 0xff;
		u32 cb = (b >> shift) & 0xff;

		out |= ((ca * (255 - w) + cb * w) / 255) << shift;
	}
	return out;
}

static u32 rs_hue_rgb(u32 hue)
{
	u32 f = hue % 256;

	switch (hue / 256) {
	case 0: return 0xff0000 | f << 8;
	case 1: return (255 - f) << 16 | 0xff00;
	case 2: return 0xff00 | f;
	case 3: return (255 - f) << 8 | 0xff;
	case 4: return f << 16 | 0xff;
	default: return 0xff0000 | (255 - f);
	}
}

/* Eased triangle over one period, 0..255. */
static u32 rs_ease(u32 t, u32 period)
{
	u32 half = period / 2;
	u32 q = min(t < half ? t : period - t, half);

	return div_u64((u64)q * q * 255, half * half);
}

/* Fast attack, linear decay, 0..255. */
static u32 rs_beat(u32 x, u32 len)
{
	u32 rise = len / 6;

	if (x >= len)
		return 0;
	return x < rise ? x * 255 / rise : (len - x) * 255 / (len - rise);
}

static void rs_set_led(struct rs2 *rs, int i, u32 level)
{
	rs->ring[i] = rs_scale(rs->color, level);
}

static void rs_fill(struct rs2 *rs, u32 level)
{
	for (int i = 0; i < RING; i++)
		rs_set_led(rs, i, level);
}

/* Each render function starts from a dark ring. */
static void render_off(struct rs2 *rs, u32 t, u32 period)
{
}

static void render_solid(struct rs2 *rs, u32 t, u32 period)
{
	rs_fill(rs, 255);
}

static void render_pulse(struct rs2 *rs, u32 t, u32 period)
{
	rs_fill(rs, PULSE_MIN_LEVEL + rs_ease(t, period) * (255 - PULSE_MIN_LEVEL) / 255);
}

static void render_spin(struct rs2 *rs, u32 t, u32 period)
{
	u32 head = t * RING / period;

	for (int i = 0; i < RING; i++)
		rs_set_led(rs, i, spin_levels[(head + RING - i) % RING]);
}

static void render_rainbow(struct rs2 *rs, u32 t, u32 period)
{
	u32 base = t * HUE_STEPS / period;

	for (int i = 0; i < RING; i++)
		rs->ring[i] = rs_hue_rgb((base + i * (HUE_STEPS / RING)) % HUE_STEPS);
}

static void render_breathe(struct rs2 *rs, u32 t, u32 period)
{
	u32 idx = t * 128 / period;

	rs_fill(rs, breathe_lut[idx < 64 ? idx : 127 - idx]);
}

static void render_heartbeat(struct rs2 *rs, u32 t, u32 period)
{
	u32 pm = t * 1000 / period;
	u32 level = rs_beat(pm, 150);

	if (pm >= 200)
		level = max(level, rs_beat(pm - 200, 150) * 3 / 4);
	rs_fill(rs, level);
}

static void render_strobe(struct rs2 *rs, u32 t, u32 period)
{
	if (t < STROBE_FLASH_MS)
		rs_fill(rs, 255);
}

static void render_comet(struct rs2 *rs, u32 t, u32 period)
{
	u32 head = t * RING / period;

	for (int i = 0; i < RING; i++)
		rs_set_led(rs, i, comet_levels[(head + RING - i) % RING]);
}

static void render_bounce(struct rs2 *rs, u32 t, u32 period)
{
	u32 step = t * 2 * (RING - 1) / period;	/* 0, 1, 2, 3 -> LED 0 1 2 1 */

	rs_set_led(rs, step < RING ? step : 2 * (RING - 1) - step, 255);
}

static void render_chase(struct rs2 *rs, u32 t, u32 period)
{
	u32 offset = t * 4 * RING / period % RING;

	rs_set_led(rs, offset, 255);
}

static void render_dual_spin(struct rs2 *rs, u32 t, u32 period)
{
	render_spin(rs, t * 2 % period, period);
}

static void render_wipe(struct rs2 *rs, u32 t, u32 period)
{
	u32 step = t * 2 * RING / period;

	for (int i = 0; i < RING; i++)
		if (step < RING ? i <= step : i >= step - RING + 1)
			rs_set_led(rs, i, 255);
}

static void render_candle(struct rs2 *rs, u32 t, u32 period)
{
	for (int i = 0; i < RING; i++) {
		int target = CANDLE_MIN + get_random_u32_below(256 - CANDLE_MIN);

		rs->aux[i] += (target - (int)rs->aux[i]) / 4;
		rs_set_led(rs, i, rs->aux[i]);
	}
}

static void render_twinkle(struct rs2 *rs, u32 t, u32 period)
{
	for (int i = 0; i < RING; i++) {
		if (rs->rising & BIT(i)) {
			rs->aux[i] = min(rs->aux[i] + TWINKLE_RISE, 255);
			if (rs->aux[i] == 255)
				rs->rising &= ~BIT(i);
		} else if (rs->aux[i]) {
			rs->aux[i] -= min_t(u32, rs->aux[i], TWINKLE_FALL);
		} else if (!get_random_u32_below(TWINKLE_ODDS)) {
			rs->rising |= BIT(i);
		}
		rs->ring[i] = rs_blend(rs->color2, rs->color, rs->aux[i]);
	}
}

static void render_rainbow_spin(struct rs2 *rs, u32 t, u32 period)
{
	u32 head = t * RING / period;

	for (int i = 0; i < RING; i++)
		rs->ring[i] = rs_hue_rgb((i + RING - head) % RING * (HUE_STEPS / RING));
}

static void render_gradient(struct rs2 *rs, u32 t, u32 period)
{
	for (int i = 0; i < RING; i++) {
		u32 q = (i * 256 / RING + t * 256 / period) % 256;

		rs->ring[i] = rs_blend(rs->color, rs->color2, (q < 128 ? q : 255 - q) * 2);
	}
}

static void render_alternate(struct rs2 *rs, u32 t, u32 period)
{
	u32 swap = t >= period / 2;

	for (int i = 0; i < RING; i++)
		rs->ring[i] = (i & 1) == swap ? rs->color : rs->color2;
}

static void render_level(struct rs2 *rs, u32 t, u32 period)
{
	u32 lit = (rs->value * RING + 50) / 100;

	for (int i = 0; i < RING; i++)
		rs->ring[i] = i < lit ? rs->color : rs->color2;
}

static void render_progress(struct rs2 *rs, u32 t, u32 period)
{
	u32 lit = (rs->value * RING + 50) / 100;

	render_level(rs, t, period);
	if (lit < RING)
		rs->ring[lit] = rs_blend(rs->color2, rs->color, rs_ease(t, period));
}

static const struct rs_pattern_desc patterns[] = {
	[PAT_OFF] = { "off", render_off, false },
	[PAT_SOLID] = { "solid", render_solid, false },
	[PAT_PULSE] = { "pulse", render_pulse, true },
	[PAT_SPIN] = { "spin", render_spin, true },
	[PAT_RAINBOW] = { "rainbow", render_rainbow, true },
	[PAT_BREATHE] = { "breathe", render_breathe, true },
	[PAT_HEARTBEAT] = { "heartbeat", render_heartbeat, true },
	[PAT_STROBE] = { "strobe", render_strobe, true },
	[PAT_COMET] = { "comet", render_comet, true },
	[PAT_BOUNCE] = { "bounce", render_bounce, true },
	[PAT_CHASE] = { "chase", render_chase, true },
	[PAT_DUAL_SPIN] = { "dual-spin", render_dual_spin, true },
	[PAT_WIPE] = { "wipe", render_wipe, true },
	[PAT_CANDLE] = { "candle", render_candle, true },
	[PAT_TWINKLE] = { "twinkle", render_twinkle, true },
	[PAT_RAINBOW_SPIN] = { "rainbow-spin", render_rainbow_spin, true },
	[PAT_GRADIENT] = { "gradient", render_gradient, true },
	[PAT_ALTERNATE] = { "alternate", render_alternate, true },
	[PAT_LEVEL] = { "level", render_level, false },
	[PAT_PROGRESS] = { "progress", render_progress, true },
};
static_assert(ARRAY_SIZE(patterns) == PAT_COUNT);

/* Write rs->shown to the LEDs. Called with rs->lock held. */
static int rs_flush(struct rs2 *rs)
{
	u8 *p = rs->buf;

	memset(p, 0, 4);
	p += 4;
	for (int i = 0; i < RING; i++) {
		u32 rgb = rs_scale(rs->shown[i], rs->brightness);

		*p++ = 0xe0 | 31;
		*p++ = rgb & 0xff;
		*p++ = (rgb >> 8) & 0xff;
		*p++ = rgb >> 16;
	}
	memset(p, 0xff, 4);
	return spi_write(rs->spi, rs->buf, FRAME_BYTES);
}

/* Render the pattern and show it. Called with rs->lock held. */
static int rs_render(struct rs2 *rs)
{
	u32 period = rs->period_ms;
	u32 t = (u32)ktime_ms_delta(ktime_get(), rs->pattern_start) % period;

	memset(rs->ring, 0, sizeof(rs->ring));
	patterns[rs->pattern].render(rs, t, period);
	if (rs->shown_valid && !memcmp(rs->ring, rs->shown, sizeof(rs->ring)))
		return 0;
	memcpy(rs->shown, rs->ring, sizeof(rs->ring));
	rs->shown_valid = true;
	return rs_flush(rs);
}

static void rs_pattern_frame(struct work_struct *work)
{
	struct rs2 *rs = container_of(to_delayed_work(work), struct rs2, pattern_work);

	guard(mutex)(&rs->lock);
	rs_render(rs);
	if (patterns[rs->pattern].animated)
		schedule_delayed_work(&rs->pattern_work, msecs_to_jiffies(PATTERN_FRAME_MS));
}

/* Called with rs->lock held. */
static int rs_set_pattern(struct rs2 *rs, enum rs_pattern pat)
{
	cancel_delayed_work(&rs->pattern_work);
	rs->pattern = pat;
	rs->pattern_start = ktime_get();
	rs->rising = 0;
	memset(rs->aux, 0, sizeof(rs->aux));
	if (patterns[pat].animated)
		schedule_delayed_work(&rs->pattern_work, msecs_to_jiffies(PATTERN_FRAME_MS));
	return rs_render(rs);
}

/* Redraw at once after a setting changed, keeping the phase. */
static ssize_t rs_refresh(struct rs2 *rs, size_t count)
{
	if (rs->pattern == PAT_OFF) {
		/* pattern_brightness also scales the pixels set by hand */
		int ret = rs_flush(rs);

		return ret ?: count;
	}
	return rs_render(rs) ?: count;
}

static int rs_parse_rgb(const char *buf, size_t count, u32 *rgb)
{
	char tmp[16];
	char *s;

	if (count >= sizeof(tmp))
		return -EINVAL;
	memcpy(tmp, buf, count);
	tmp[count] = 0;
	s = strim(tmp);
	if (s[0] == '#')
		s++;
	else if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
		s += 2;
	if (strlen(s) != 6)
		return -EINVAL;
	for (int i = 0; i < 6; i++)
		if (!isxdigit(s[i]))
			return -EINVAL;
	return kstrtou32(s, 16, rgb);
}

static ssize_t pattern_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct rs2 *rs = dev_get_drvdata(dev);

	guard(mutex)(&rs->lock);
	return sysfs_emit(buf, "%s\n", patterns[rs->pattern].name);
}

static ssize_t pattern_store(struct device *dev, struct device_attribute *attr,
			     const char *buf, size_t count)
{
	struct rs2 *rs = dev_get_drvdata(dev);
	int i;

	for (i = 0; i < PAT_COUNT; i++)
		if (sysfs_streq(buf, patterns[i].name))
			break;
	if (i == PAT_COUNT)
		return -EINVAL;
	guard(mutex)(&rs->lock);
	return rs_set_pattern(rs, i) ?: count;
}

static ssize_t patterns_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	int len = 0;

	for (int i = 0; i < PAT_COUNT; i++)
		len += sysfs_emit_at(buf, len, "%s%c", patterns[i].name, i == PAT_COUNT - 1 ? '\n' : ' ');
	return len;
}

static ssize_t rs_color_store(struct device *dev, const char *buf, size_t count, bool second)
{
	struct rs2 *rs = dev_get_drvdata(dev);
	u32 color;
	int ret;

	ret = rs_parse_rgb(buf, count, &color);
	if (ret)
		return ret;
	guard(mutex)(&rs->lock);
	*(second ? &rs->color2 : &rs->color) = color;
	return rs_refresh(rs, count);
}

static ssize_t pattern_color_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct rs2 *rs = dev_get_drvdata(dev);

	guard(mutex)(&rs->lock);
	return sysfs_emit(buf, "%06x\n", rs->color);
}

static ssize_t pattern_color_store(struct device *dev, struct device_attribute *attr,
				   const char *buf, size_t count)
{
	return rs_color_store(dev, buf, count, false);
}

static ssize_t pattern_color2_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct rs2 *rs = dev_get_drvdata(dev);

	guard(mutex)(&rs->lock);
	return sysfs_emit(buf, "%06x\n", rs->color2);
}

static ssize_t pattern_color2_store(struct device *dev, struct device_attribute *attr,
				    const char *buf, size_t count)
{
	return rs_color_store(dev, buf, count, true);
}

static ssize_t rs_u32_store(struct device *dev, const char *buf, size_t count,
			    u32 *field, u32 min, u32 max)
{
	struct rs2 *rs = dev_get_drvdata(dev);
	u32 v;
	int ret;

	ret = kstrtou32(buf, 10, &v);
	if (ret)
		return ret;
	if (v < min || v > max)
		return -EINVAL;
	guard(mutex)(&rs->lock);
	*field = v;
	return rs_refresh(rs, count);
}

#define RS_U32_ATTR(_name, _field, _min, _max)						\
static ssize_t _name##_show(struct device *dev, struct device_attribute *attr, char *buf)	\
{											\
	struct rs2 *rs = dev_get_drvdata(dev);						\
											\
	guard(mutex)(&rs->lock);							\
	return sysfs_emit(buf, "%u\n", rs->_field);					\
}											\
static ssize_t _name##_store(struct device *dev, struct device_attribute *attr,	\
			     const char *buf, size_t count)				\
{											\
	struct rs2 *rs = dev_get_drvdata(dev);						\
											\
	return rs_u32_store(dev, buf, count, &rs->_field, _min, _max);			\
}											\
static DEVICE_ATTR_RW(_name)

RS_U32_ATTR(pattern_brightness, brightness, 0, 255);
RS_U32_ATTR(pattern_value, value, 0, 100);
RS_U32_ATTR(pattern_period_ms, period_ms, PERIOD_MIN_MS, PERIOD_MAX_MS);

/* "<index> <RRGGBB>": one LED, 0..2. The pattern becomes "off" and the other LEDs keep their colour. */
static ssize_t pixel_store(struct device *dev, struct device_attribute *attr,
			   const char *buf, size_t count)
{
	struct rs2 *rs = dev_get_drvdata(dev);
	char tmp[16];
	char *s, *idx;
	unsigned int i;
	u32 rgb;
	int ret;

	if (count >= sizeof(tmp))
		return -EINVAL;
	memcpy(tmp, buf, count);
	tmp[count] = 0;
	s = strim(tmp);
	idx = strsep(&s, " ");
	if (!s || kstrtouint(idx, 10, &i) || i >= RING)
		return -EINVAL;
	ret = rs_parse_rgb(s, strlen(s), &rgb);
	if (ret)
		return ret;

	guard(mutex)(&rs->lock);
	rs->pattern = PAT_OFF;
	cancel_delayed_work(&rs->pattern_work);
	rs->shown[i] = rgb;
	return rs_flush(rs) ?: count;
}

/* Boot stages, written by respeaker-stage@.service. A stage changes the LEDs only
 * while the boot patterns show, so a stage that ends after an application took
 * the LEDs over leaves them alone. */
static const struct {
	const char *name;
	enum rs_pattern pattern;
	u32 color;
	u32 color2;
	u32 period_ms;
	u32 value;
} stages[] = {
	{ "sysinit", PAT_PROGRESS, 0x0040ff, 0x000008, 1500, 20 },
	{ "local-fs", PAT_PROGRESS, 0x0040ff, 0x000008, 1500, 40 },
	{ "basic", PAT_PROGRESS, 0x0040ff, 0x000008, 1500, 55 },
	{ "network-online", PAT_PROGRESS, 0x00c0c0, 0x000008, 1500, 75 },
	{ "multi-user", PAT_PROGRESS, 0x00c0c0, 0x000008, 1500, 90 },
	{ "ready", PAT_BREATHE, 0x00c040, 0x000000, 4000, 0 },
};

static ssize_t stage_store(struct device *dev, struct device_attribute *attr,
			   const char *buf, size_t count)
{
	struct rs2 *rs = dev_get_drvdata(dev);

	for (int i = 0; i < ARRAY_SIZE(stages); i++) {
		if (!sysfs_streq(buf, stages[i].name))
			continue;
		guard(mutex)(&rs->lock);
		if (rs->pattern != PAT_BREATHE && rs->pattern != PAT_PROGRESS)
			return count;
		rs->color = stages[i].color;
		rs->color2 = stages[i].color2;
		rs->period_ms = stages[i].period_ms;
		rs->value = stages[i].value;
		return rs_set_pattern(rs, stages[i].pattern) ?: count;
	}
	return -EINVAL;
}

static DEVICE_ATTR_RW(pattern);
static DEVICE_ATTR_RO(patterns);
static DEVICE_ATTR_RW(pattern_color);
static DEVICE_ATTR_RW(pattern_color2);
static DEVICE_ATTR_WO(pixel);
static DEVICE_ATTR_WO(stage);

static struct attribute *rs_attrs[] = {
	&dev_attr_pattern.attr,
	&dev_attr_patterns.attr,
	&dev_attr_pattern_color.attr,
	&dev_attr_pattern_color2.attr,
	&dev_attr_pattern_brightness.attr,
	&dev_attr_pattern_value.attr,
	&dev_attr_pattern_period_ms.attr,
	&dev_attr_pixel.attr,
	&dev_attr_stage.attr,
	NULL
};
ATTRIBUTE_GROUPS(rs);

/* A write to a LED class device stops the pattern, as a pixel write does. */
static int rs_led_set(struct led_classdev *cdev, enum led_brightness level)
{
	struct led_classdev_mc *mc = lcdev_to_mccdev(cdev);
	struct rs_led *led = container_of(mc, struct rs_led, mc);
	struct rs2 *rs = led->rs;

	led_mc_calc_color_components(mc, level);
	guard(mutex)(&rs->lock);
	rs->pattern = PAT_OFF;
	cancel_delayed_work(&rs->pattern_work);
	rs->shown[led->index] = mc->subled_info[0].brightness << 16 |
				mc->subled_info[1].brightness << 8 |
				mc->subled_info[2].brightness;
	return rs_flush(rs);
}

static int rs_register_led(struct rs2 *rs, int index)
{
	static const int colors[3] = { LED_COLOR_ID_RED, LED_COLOR_ID_GREEN, LED_COLOR_ID_BLUE };
	struct device *dev = &rs->spi->dev;
	struct rs_led *led = &rs->leds[index];

	led->rs = rs;
	led->index = index;
	for (int c = 0; c < 3; c++) {
		led->sub[c].color_index = colors[c];
		led->sub[c].intensity = 255;
		led->sub[c].channel = c;
	}
	led->mc.subled_info = led->sub;
	led->mc.num_colors = 3;
	led->mc.led_cdev.name = devm_kasprintf(dev, GFP_KERNEL, "respeaker-2mic:rgb:led%d", index);
	if (!led->mc.led_cdev.name)
		return -ENOMEM;
	led->mc.led_cdev.max_brightness = 255;
	led->mc.led_cdev.brightness_set_blocking = rs_led_set;
	return devm_led_classdev_multicolor_register(dev, &led->mc);
}

/* Runs before the LED class devices go away: devm releases in reverse order. */
static void rs_stop(void *data)
{
	struct rs2 *rs = data;

	cancel_delayed_work_sync(&rs->pattern_work);
	guard(mutex)(&rs->lock);
	rs->pattern = PAT_OFF;
	memset(rs->shown, 0, sizeof(rs->shown));
	rs_flush(rs);
}

/* Write a mixer control. Called with card->controls_rwsem held for writing. */
static int rs_ctl_write(struct snd_card *card, const char *name, const long *values, int count)
{
	struct snd_ctl_elem_value *uval __free(kfree) = kzalloc(sizeof(*uval), GFP_KERNEL);
	struct snd_kcontrol *kctl = snd_ctl_find_id_mixer(card, name);
	struct snd_ctl_elem_info info = { };
	int ret;

	if (!uval)
		return -ENOMEM;
	if (!kctl)
		return -ENOENT;
	info.id = kctl->id;
	ret = kctl->info(kctl, &info);
	if (ret)
		return ret;
	for (int i = 0; i < info.count; i++) {
		long v = values[min(i, count - 1)];

		if (info.type == SNDRV_CTL_ELEM_TYPE_ENUMERATED)
			uval->value.enumerated.item[i] = v;
		else
			uval->value.integer.value[i] = v;
	}
	uval->id = kctl->id;
	ret = kctl->put(kctl, uval);
	if (ret > 0)
		snd_ctl_notify(card, SNDRV_CTL_EVENT_MASK_VALUE, &kctl->id);
	return ret < 0 ? ret : 0;
}

/* Master: the speaker and the headphone volume, 0..127, in one stereo control. */
static int rs_master_info(struct snd_kcontrol *kctl, struct snd_ctl_elem_info *info)
{
	info->type = SNDRV_CTL_ELEM_TYPE_INTEGER;
	info->count = 2;
	info->value.integer.min = 0;
	info->value.integer.max = 127;
	return 0;
}

static int rs_master_get(struct snd_kcontrol *kctl, struct snd_ctl_elem_value *uval)
{
	struct snd_kcontrol *spk = snd_ctl_find_id_mixer(kctl->private_data, "Speaker Playback Volume");

	if (!spk)
		return -ENOENT;
	return spk->get(spk, uval);
}

/* Called with controls_rwsem held for writing by the control core. */
static int rs_master_put(struct snd_kcontrol *kctl, struct snd_ctl_elem_value *uval)
{
	struct snd_card *card = kctl->private_data;
	const long *v = uval->value.integer.value;
	int ret;

	if (v[0] < 0 || v[0] > 127 || v[1] < 0 || v[1] > 127)
		return -EINVAL;
	ret = rs_ctl_write(card, "Speaker Playback Volume", v, 2);
	if (!ret)
		ret = rs_ctl_write(card, "Headphone Playback Volume", v, 2);
	return ret ?: 1;
}

static struct snd_card *rs_find_card(void)
{
	for (int i = 0; i < SNDRV_CARDS; i++) {
		struct snd_card *card = snd_card_ref(i);

		if (!card)
			continue;
		if (!strcmp(card->id, card_id))
			return card;
		snd_card_unref(card);
	}
	return NULL;
}

static void rs_audio_setup(struct work_struct *work)
{
	struct rs2 *rs = container_of(to_delayed_work(work), struct rs2, audio_work);
	struct snd_card *card __free(snd_card_unref) = rs_find_card();
	struct device *dev = &rs->spi->dev;
	struct snd_kcontrol_new tmpl = {
		.iface = SNDRV_CTL_ELEM_IFACE_MIXER,
		.name = "Master Playback Volume",
		.access = SNDRV_CTL_ELEM_ACCESS_READWRITE | SNDRV_CTL_ELEM_ACCESS_TLV_READ,
		.info = rs_master_info,
		.get = rs_master_get,
		.put = rs_master_put,
	};
	struct snd_kcontrol *spk;
	int ret;

	if (!card) {
		if (++rs->audio_tries < AUDIO_POLL_TRIES)
			schedule_delayed_work(&rs->audio_work, msecs_to_jiffies(AUDIO_POLL_MS));
		else
			dev_warn(dev, "sound card %s not found\n", card_id);
		return;
	}

	scoped_guard(rwsem_write, &card->controls_rwsem) {
		for (int i = 0; i < ARRAY_SIZE(codec_defaults); i++) {
			ret = rs_ctl_write(card, codec_defaults[i].name, &codec_defaults[i].value, 1);
			if (ret)
				dev_warn(dev, "%s: %d\n", codec_defaults[i].name, ret);
		}
		spk = snd_ctl_find_id_mixer(card, "Speaker Playback Volume");
		if (spk)
			tmpl.tlv.p = spk->tlv.p;
	}

	rs->master = snd_ctl_new1(&tmpl, card);
	if (!rs->master)
		return;
	ret = snd_ctl_add(card, rs->master);
	if (ret) {
		rs->master = NULL;
		dev_warn(dev, "Master control: %d\n", ret);
		return;
	}
	rs->card_number = card->number;
	dev_info(dev, "set up sound card %s\n", card_id);
}

/* Remove the Master control while the card still exists. */
static void rs_audio_stop(void *data)
{
	struct rs2 *rs = data;
	struct snd_card *card __free(snd_card_unref) = NULL;

	cancel_delayed_work_sync(&rs->audio_work);
	if (rs->card_number < 0)
		return;
	card = snd_card_ref(rs->card_number);
	if (card && !strcmp(card->id, card_id) && snd_ctl_find_id_mixer(card, "Master Playback Volume") == rs->master)
		snd_ctl_remove(card, rs->master);
}

static int rs_probe(struct spi_device *spi)
{
	struct device *dev = &spi->dev;
	struct rs2 *rs;
	int ret;

	rs = devm_kzalloc(dev, sizeof(*rs), GFP_KERNEL);
	if (!rs)
		return -ENOMEM;
	rs->spi = spi;
	rs->color = boot_color & 0xffffff;
	rs->color2 = 0;
	rs->brightness = 255;
	rs->value = 0;
	rs->period_ms = PERIOD_DEFAULT_MS;
	ret = devm_mutex_init(dev, &rs->lock);
	if (ret)
		return ret;
	INIT_DELAYED_WORK(&rs->pattern_work, rs_pattern_frame);
	spi_set_drvdata(spi, rs);

	for (int i = 0; i < RING; i++) {
		ret = rs_register_led(rs, i);
		if (ret)
			return dev_err_probe(dev, ret, "LED %d\n", i);
	}
	ret = devm_add_action_or_reset(dev, rs_stop, rs);
	if (ret)
		return ret;

	rs->card_number = -1;
	INIT_DELAYED_WORK(&rs->audio_work, rs_audio_setup);
	ret = devm_add_action_or_reset(dev, rs_audio_stop, rs);
	if (ret)
		return ret;
	if (card_id && *card_id)
		schedule_delayed_work(&rs->audio_work, 0);

	guard(mutex)(&rs->lock);
	return rs_set_pattern(rs, boot_animation ? PAT_BREATHE : PAT_OFF);
}

/* The LEDs keep their last frame without power to the Pi only if the HAT stays powered. */
static void rs_shutdown(struct spi_device *spi)
{
	rs_stop(spi_get_drvdata(spi));
}

static const struct of_device_id rs_of_match[] = {
	{ .compatible = "seeed,respeaker-2mic-leds" },
	{ }
};
MODULE_DEVICE_TABLE(of, rs_of_match);

static const struct spi_device_id rs_spi_ids[] = {
	{ "respeaker-2mic-leds" },
	{ }
};
MODULE_DEVICE_TABLE(spi, rs_spi_ids);

static struct spi_driver rs_driver = {
	.driver = {
		.name = "respeaker-2mic",
		.of_match_table = rs_of_match,
		.dev_groups = rs_groups,
	},
	.probe = rs_probe,
	.shutdown = rs_shutdown,
	.id_table = rs_spi_ids,
};
module_spi_driver(rs_driver);

MODULE_DESCRIPTION("Seeed ReSpeaker 2-Mic Pi HAT APA102 LEDs and patterns");
MODULE_LICENSE("Dual MIT/GPL");
