// SPDX-License-Identifier: MIT OR GPL-2.0-only
/*
 * WM8960 codec of the Seeed ReSpeaker 2-Mic Pi HAT, as the HAT wires it: a
 * 12.288 MHz MCLK, the Pi as I2S clock provider, the two microphones on
 * LINPUT1 and RINPUT1, a speaker on the class D output and a headphone jack.
 * The routing and the gains are fixed at probe. Users get two controls:
 * "Master Playback Volume" (speaker and headphone together) and "Capture"
 * (the input PGA, with a mute switch).
 * The I2C bus is write-only, so regmap keeps a cache of every register.
 */
#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/regmap.h>
#include <sound/pcm_params.h>
#include <sound/soc.h>
#include <sound/tlv.h>

#define R_LINVOL	0x00
#define R_RINVOL	0x01
#define R_LOUT1	0x02
#define R_ROUT1	0x03
#define R_CLOCK1	0x04
#define R_DACCTL1	0x05
#define R_IFACE1	0x07
#define R_LDAC		0x0a
#define R_RDAC		0x0b
#define R_RESET		0x0f
#define R_LADC		0x15
#define R_RADC		0x16
#define R_POWER1	0x19
#define R_POWER2	0x1a
#define R_LINPATH	0x20
#define R_RINPATH	0x21
#define R_LOUTMIX	0x22
#define R_ROUTMIX	0x25
#define R_LOUT2		0x28
#define R_ROUT2		0x29
#define R_BYPASS1	0x2d
#define R_BYPASS2	0x2e
#define R_POWER3	0x2f
#define R_CLASSD1	0x31
#define R_CLASSD3	0x33

#define VU		BIT(8)		/* volume update: latches the left and right values */
#define INMUTE		BIT(7)
#define DACMU		BIT(3)
#define OUT_VOL		110		/* -17 dB */
#define DAC_VOL		230		/* -12.5 dB */
#define ADC_VOL		195		/* 0 dB */
#define IN_VOL		30		/* +5.25 dB */
/* LINPUT1 to the inverting PGA input, PGA to the boost mixer, boost +13 dB */
#define INPATH		(BIT(8) | 1 << 4 | BIT(3))
#define D2O		BIT(8)		/* DAC to the output mixer */
#define SPK_OP_EN	(3 << 6)
#define CLASSD_GAIN	(4 << 3 | 4)	/* DC and AC gain +5.1 dB */
#define CLASSD_GAIN_MASK	0x3f
/* POWER1: VMID 2 x 50k, VREF, input boost mixers, ADCs. The mic bias stays off. */
#define POWER1_VMID_FAST	(3 << 7 | BIT(6))
#define POWER1_ON	(1 << 7 | BIT(6) | BIT(5) | BIT(4) | BIT(3) | BIT(2))
/* POWER2: DACs, headphone outputs, speaker outputs */
#define POWER2_ON	(BIT(8) | BIT(7) | BIT(6) | BIT(5) | BIT(4) | BIT(3))
/* POWER3: input PGAs, output mixers */
#define POWER3_ON	(BIT(5) | BIT(4) | BIT(3) | BIT(2))
#define IFACE_I2S	0x02
#define WL_SHIFT	2
#define ADCDIV_SHIFT	6
#define DACDIV_SHIFT	3
#define DIV_MASK	(7 << ADCDIV_SHIFT | 7 << DACDIV_SHIFT)
#define MCLK_HZ		12288000

static const struct reg_default rs_defaults[] = {
	{ 0x00, 0x0a7 }, { 0x01, 0x0a7 }, { 0x02, 0x000 }, { 0x03, 0x000 },
	{ 0x04, 0x000 }, { 0x05, 0x008 }, { 0x06, 0x000 }, { 0x07, 0x00a },
	{ 0x08, 0x1c0 }, { 0x09, 0x000 }, { 0x0a, 0x0ff }, { 0x0b, 0x0ff },
	{ 0x10, 0x000 }, { 0x11, 0x07b }, { 0x12, 0x100 }, { 0x13, 0x032 },
	{ 0x14, 0x000 }, { 0x15, 0x0c3 }, { 0x16, 0x0c3 }, { 0x17, 0x1c0 },
	{ 0x18, 0x000 }, { 0x19, 0x000 }, { 0x1a, 0x000 }, { 0x1b, 0x000 },
	{ 0x1c, 0x000 }, { 0x1d, 0x000 }, { 0x20, 0x100 }, { 0x21, 0x100 },
	{ 0x22, 0x050 }, { 0x25, 0x050 }, { 0x26, 0x000 }, { 0x27, 0x000 },
	{ 0x28, 0x000 }, { 0x29, 0x000 }, { 0x2a, 0x040 }, { 0x2b, 0x000 },
	{ 0x2c, 0x000 }, { 0x2d, 0x050 }, { 0x2e, 0x050 }, { 0x2f, 0x000 },
	{ 0x30, 0x002 }, { 0x31, 0x037 }, { 0x33, 0x080 }, { 0x34, 0x008 },
	{ 0x35, 0x031 }, { 0x36, 0x026 }, { 0x37, 0x0e9 },
};

static bool rs_volatile(struct device *dev, unsigned int reg)
{
	return reg == R_RESET;
}

static const struct regmap_config rs_regmap = {
	.reg_bits = 7,
	.val_bits = 9,
	.max_register = 0x37,
	.volatile_reg = rs_volatile,
	.reg_defaults = rs_defaults,
	.num_reg_defaults = ARRAY_SIZE(rs_defaults),
	.cache_type = REGCACHE_MAPLE,
};

/* Routing and gains after the references are up. The DAC stays muted until the end. */
static const struct reg_sequence rs_init[] = {
	{ R_POWER1, POWER1_ON },
	{ R_POWER3, POWER3_ON },
	{ R_LINPATH, INPATH },
	{ R_RINPATH, INPATH },
	{ R_LINVOL, IN_VOL },
	{ R_RINVOL, VU | IN_VOL },
	{ R_LADC, ADC_VOL },
	{ R_RADC, VU | ADC_VOL },
	{ R_LDAC, DAC_VOL },
	{ R_RDAC, VU | DAC_VOL },
	{ R_LOUTMIX, D2O },
	{ R_ROUTMIX, D2O },
	{ R_BYPASS1, 0 },
	{ R_BYPASS2, 0 },
	{ R_LOUT1, OUT_VOL },
	{ R_ROUT1, VU | OUT_VOL },
	{ R_LOUT2, OUT_VOL },
	{ R_ROUT2, VU | OUT_VOL },
	{ R_CLASSD1, 0x037 | SPK_OP_EN },
	{ R_POWER2, POWER2_ON },
};

static const DECLARE_TLV_DB_SCALE(out_tlv, -7300, 100, 0);
static const DECLARE_TLV_DB_SCALE(in_tlv, -1725, 75, 0);

/* Codes below 48 mute the output, so the control starts at 48 (-73 dB). */
#define MASTER_MIN	48

static int rs_master_info(struct snd_kcontrol *kctl, struct snd_ctl_elem_info *info)
{
	info->type = SNDRV_CTL_ELEM_TYPE_INTEGER;
	info->count = 2;
	info->value.integer.min = MASTER_MIN;
	info->value.integer.max = 127;
	return 0;
}

static int rs_master_get(struct snd_kcontrol *kctl, struct snd_ctl_elem_value *uval)
{
	struct snd_soc_component *c = snd_kcontrol_chip(kctl);

	uval->value.integer.value[0] = max(snd_soc_component_read(c, R_LOUT2) & 0x7f, MASTER_MIN);
	uval->value.integer.value[1] = max(snd_soc_component_read(c, R_ROUT2) & 0x7f, MASTER_MIN);
	return 0;
}

/* The VU bit on the right channel write latches both channels. */
static int rs_master_put(struct snd_kcontrol *kctl, struct snd_ctl_elem_value *uval)
{
	struct snd_soc_component *c = snd_kcontrol_chip(kctl);
	long l = uval->value.integer.value[0];
	long r = uval->value.integer.value[1];
	int changed;

	if (l < MASTER_MIN || l > 127 || r < MASTER_MIN || r > 127)
		return -EINVAL;
	changed = (snd_soc_component_read(c, R_LOUT2) & 0x7f) != l ||
		  (snd_soc_component_read(c, R_ROUT2) & 0x7f) != r;
	snd_soc_component_write(c, R_LOUT2, l);
	snd_soc_component_write(c, R_ROUT2, VU | r);
	snd_soc_component_write(c, R_LOUT1, l);
	snd_soc_component_write(c, R_ROUT1, VU | r);
	return changed;
}

static const struct snd_kcontrol_new rs_controls[] = {
	{
		.iface = SNDRV_CTL_ELEM_IFACE_MIXER,
		.name = "Master Playback Volume",
		.access = SNDRV_CTL_ELEM_ACCESS_READWRITE | SNDRV_CTL_ELEM_ACCESS_TLV_READ,
		.tlv.p = out_tlv,
		.info = rs_master_info,
		.get = rs_master_get,
		.put = rs_master_put,
	},
	SOC_DOUBLE_R_TLV("Capture Volume", R_LINVOL, R_RINVOL, 0, 63, 0, in_tlv),
	SOC_DOUBLE_R("Capture Switch", R_LINVOL, R_RINVOL, 7, 1, 1),
};

static const struct snd_soc_dapm_widget rs_widgets[] = {
	SND_SOC_DAPM_OUTPUT("OUT"),
	SND_SOC_DAPM_INPUT("MIC"),
};

static const struct snd_soc_dapm_route rs_routes[] = {
	{ "OUT", NULL, "Playback" },
	{ "Capture", NULL, "MIC" },
};

/* ADCDIV and DACDIV field value for SYSCLK = MCLK = 256 x 48 kHz. */
static int rs_div(unsigned int rate)
{
	switch (rate) {
	case 48000: return 0;	/* / 1 */
	case 32000: return 1;	/* / 1.5 */
	case 24000: return 2;	/* / 2 */
	case 16000: return 3;	/* / 3 */
	case 12000: return 4;	/* / 4 */
	case 8000: return 6;	/* / 6 */
	}
	return -EINVAL;
}

static int rs_hw_params(struct snd_pcm_substream *substream, struct snd_pcm_hw_params *params,
			struct snd_soc_dai *dai)
{
	struct snd_soc_component *c = dai->component;
	int div = rs_div(params_rate(params));
	unsigned int wl;

	if (div < 0)
		return div;
	switch (params_width(params)) {
	case 16: wl = 0; break;
	case 20: wl = 1; break;
	case 24: wl = 2; break;
	case 32: wl = 3; break;
	default: return -EINVAL;
	}
	snd_soc_component_write(c, R_IFACE1, IFACE_I2S | wl << WL_SHIFT);
	return snd_soc_component_update_bits(c, R_CLOCK1, DIV_MASK,
					     div << ADCDIV_SHIFT | div << DACDIV_SHIFT) < 0 ? -EIO : 0;
}

static int rs_set_fmt(struct snd_soc_dai *dai, unsigned int fmt)
{
	return fmt == (SND_SOC_DAIFMT_I2S | SND_SOC_DAIFMT_NB_NF | SND_SOC_DAIFMT_CBC_CFC) ? 0 : -EINVAL;
}

static int rs_set_sysclk(struct snd_soc_dai *dai, int clk_id, unsigned int freq, int dir)
{
	return freq == 0 || freq == MCLK_HZ ? 0 : -EINVAL;
}

#define RS_RATES (SNDRV_PCM_RATE_8000 | SNDRV_PCM_RATE_16000 | SNDRV_PCM_RATE_32000 | \
		  SNDRV_PCM_RATE_48000 | SNDRV_PCM_RATE_KNOT)
#define RS_FORMATS (SNDRV_PCM_FMTBIT_S16_LE | SNDRV_PCM_FMTBIT_S20_3LE | SNDRV_PCM_FMTBIT_S24_LE | \
		    SNDRV_PCM_FMTBIT_S32_LE)

static int rs_startup(struct snd_pcm_substream *substream, struct snd_soc_dai *dai)
{
	static const unsigned int rates[] = { 8000, 12000, 16000, 24000, 32000, 48000 };
	static const struct snd_pcm_hw_constraint_list list = {
		.count = ARRAY_SIZE(rates),
		.list = rates,
	};

	return snd_pcm_hw_constraint_list(substream->runtime, 0, SNDRV_PCM_HW_PARAM_RATE, &list);
}

static const struct snd_soc_dai_ops rs_dai_ops = {
	.startup = rs_startup,
	.hw_params = rs_hw_params,
	.set_fmt = rs_set_fmt,
	.set_sysclk = rs_set_sysclk,
};

static struct snd_soc_dai_driver rs_dai = {
	.name = "respeaker-2mic-hifi",
	.playback = {
		.stream_name = "Playback",
		.channels_min = 1,
		.channels_max = 2,
		.rates = RS_RATES,
		.formats = RS_FORMATS,
	},
	.capture = {
		.stream_name = "Capture",
		.channels_min = 1,
		.channels_max = 2,
		.rates = RS_RATES,
		.formats = RS_FORMATS,
	},
	.ops = &rs_dai_ops,
	/* one LRCLK from the Pi for both directions */
	.symmetric_rate = 1,
	.symmetric_sample_bits = 1,
};

static const struct snd_soc_component_driver rs_component = {
	.controls = rs_controls,
	.num_controls = ARRAY_SIZE(rs_controls),
	.dapm_widgets = rs_widgets,
	.num_dapm_widgets = ARRAY_SIZE(rs_widgets),
	.dapm_routes = rs_routes,
	.num_dapm_routes = ARRAY_SIZE(rs_routes),
	.endianness = 1,
};

static int rs_probe(struct i2c_client *i2c)
{
	struct regmap *map = devm_regmap_init_i2c(i2c, &rs_regmap);
	int ret;

	if (IS_ERR(map))
		return dev_err_probe(&i2c->dev, PTR_ERR(map), "regmap\n");
	ret = regmap_write(map, R_RESET, 0);
	if (ret)
		return dev_err_probe(&i2c->dev, ret, "no WM8960 at 0x%02x\n", i2c->addr);
	/* charge VMID fast through 2 x 5k, then switch to 2 x 50k in rs_init */
	ret = regmap_write(map, R_POWER1, POWER1_VMID_FAST);
	if (ret)
		return ret;
	msleep(100);
	ret = regmap_multi_reg_write(map, rs_init, ARRAY_SIZE(rs_init));
	if (!ret)
		ret = regmap_update_bits(map, R_CLASSD3, CLASSD_GAIN_MASK, CLASSD_GAIN);
	if (!ret)
		ret = regmap_update_bits(map, R_DACCTL1, DACMU, 0);
	if (ret)
		return ret;
	return devm_snd_soc_register_component(&i2c->dev, &rs_component, &rs_dai, 1);
}

/* Mute and power down before the Pi stops, so that the speaker does not pop. */
static void rs_shutdown(struct i2c_client *i2c)
{
	struct regmap *map = dev_get_regmap(&i2c->dev, NULL);

	regmap_update_bits(map, R_DACCTL1, DACMU, DACMU);
	regmap_write(map, R_CLASSD1, 0x037);
	regmap_write(map, R_POWER2, 0);
	regmap_write(map, R_POWER3, 0);
	regmap_write(map, R_POWER1, 0);
}

static const struct of_device_id rs_of_match[] = {
	{ .compatible = "seeed,respeaker-2mic-wm8960" },
	{ }
};
MODULE_DEVICE_TABLE(of, rs_of_match);

static struct i2c_driver rs_driver = {
	.driver = {
		.name = "respeaker-2mic-audio",
		.of_match_table = rs_of_match,
	},
	.probe = rs_probe,
	.shutdown = rs_shutdown,
};
module_i2c_driver(rs_driver);

MODULE_DESCRIPTION("ReSpeaker 2-Mic HAT WM8960 codec with fixed routing");
MODULE_LICENSE("Dual MIT/GPL");
