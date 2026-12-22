// SPDX-License-Identifier: GPL-2.0-only
// SC2720 playback subset adapted from fplinux ums9117-sc2720-{regs,codec,calibration}.
#define BIT(n) (1u<<(n))
#define GENMASK(h,l) ((2u<<(h))-(1u<<(l)))
#define FIELD_PREP(m,v) ((v)<<__builtin_ctz(m))
#define msleep sys_wait_ms
#define usleep_range(a,b) sys_wait_ms(((a)+999)/1000)
#define udelay(x) sys_wait_ms(1)
#define dev_err(...) ((void)0)
#define ETIMEDOUT 110
typedef unsigned u32;
typedef unsigned short u16;
struct device;
struct regmap {unsigned count;struct {unsigned short offset,mask,old;} data[48];};
struct ums9117_sc2720_codec {struct regmap *regmap; int capture_dirty;};
static int regmap_read(struct regmap *r,unsigned off,unsigned *val){
    *val=adi_read(0x40608000u+off);
    return *val>65535?-1:0;
}
static int regmap_update_bits(struct regmap *r,unsigned off,unsigned mask,unsigned val){
    unsigned old;
    if(regmap_read(r,off,&old))return -1;
    unsigned i=0;
    while(i<r->count && r->data[i].offset!=off)i++;
    if(i>=48)return -1;
    if(i==r->count){r->count++;r->data[i].offset=off;r->data[i].old=old;r->data[i].mask=0;}
    r->data[i].mask|=mask;
    adi_write(0x40608000u+off,(old&~mask)|(val&mask));
    return 0;
}
#define regmap_write_bits regmap_update_bits
#define regmap_write(r,o,v) regmap_update_bits(r,o,65535,v)

#define SC2720_ANA_PMU0 0x0700U
#define SC2720_ANA_CDC2 0x0724U
#define SC2720_ANA_CDC3 0x0728U
#define SC2720_ANA_CDC4 0x072cU
#define SC2720_ANA_DCL4 0x074cU
#define SC2720_ANA_DCL6 0x0754U
#define SC2720_ANA_DCL7 0x0758U
#define SC2720_ANA_STS0 0x075cU
#define SC2720_ANA_STS2 0x0764U

#define SC2720_AUD_BG_EN BIT(12)
#define SC2720_AUD_BIAS_EN BIT(11)

#define SC2720_DAS_EN BIT(13)
#define SC2720_HP_BUFFER_EN BIT(2)
#define SC2720_PA_EN BIT(0)
#define SC2720_CDC2_OUTPUT_MASK GENMASK(13, 0)

#define SC2720_DALR_OFFSET_EN BIT(12)
#define SC2720_DACL_TO_HPL BIT(9)
#define SC2720_DACR_TO_HPR BIT(8)
#define SC2720_DACL_TO_RCV BIT(7)
#define SC2720_DACS_TO_PA BIT(6)
#define SC2720_CDC3_OUTPUT_MIXERS                                       \
	(SC2720_DACL_TO_HPL | SC2720_DACR_TO_HPR | SC2720_DACL_TO_RCV | \
	 SC2720_DACS_TO_PA)
#define SC2720_HP_GAIN_MASK GENMASK(7, 0)
#define SC2720_HP_GAIN_MUTE 0x00ffU

#define SC2720_CALDC_START BIT(15)
#define SC2720_DEPOP_CHARGE_START BIT(9)



#define SC2720_CHIP_ID_LOW 0x0c00U
#define SC2720_CHIP_ID_HIGH 0x0c04U
#define SC2720_MODULE_EN0 0x0c08U
#define SC2720_ARM_CLK_EN0 0x0c0cU
#define SC2720_SOFT_RST0 0x0c14U
#define SC2720_AUDIO_CTRL0 0x0e08U

#define SC2720_ANA_PMU1 0x0704U
#define SC2720_ANA_PMU2 0x0708U
#define SC2720_ANA_PMU3 0x070cU
#define SC2720_ANA_PMU4 0x0710U
#define SC2720_ANA_PMU5 0x0714U
#define SC2720_ANA_CLK0 0x0718U
#define SC2720_ANA_CDC0 0x071cU
#define SC2720_ANA_CDC1 0x0720U
#define SC2720_ANA_HDT0 0x0730U
#define SC2720_ANA_HDT1 0x0734U
#define SC2720_ANA_HDT2 0x0738U
#define SC2720_ANA_DCL0 0x073cU
#define SC2720_ANA_CLK1 0x077cU
#define SC2720_AUD_CFGA_LP_MODULE_CTRL 0x0830U
#define SC2720_AUD_CFGA_ANA_ET2 0x0834U
#define SC2720_AUD_CFGA_CLK_EN 0x0838U

#define SC2720_ID_LOW 0xa003U
#define SC2720_ID_HIGH 0x2720U

#define SC2720_AUD_MODULE_EN BIT(4)
#define SC2720_AUD_IF_CLOCKS (BIT(1) | BIT(0))
#define SC2720_AUD_RESETS (BIT(13) | BIT(12) | BIT(8))
#define SC2720_AUD_IF_TX_INVERT BIT(3)

#define SC2720_AUD_VB_EN BIT(15)
#define SC2720_AUD_VB_SLEEP_PD BIT(13)
#define SC2720_MICBIAS_EN BIT(10)
#define SC2720_HEADMIC_BIAS_EN BIT(9)
#define SC2720_MICBIAS_POWER_DOWN BIT(2)
#define SC2720_HEADMIC_FILTER_EN BIT(0)
#define SC2720_MICBIAS_VOLTAGE_MASK GENMASK(2, 0)
#define SC2720_MICBIAS_VOLTAGE_DEFAULT 2U
#define SC2720_ADPGA_BIAS_CURRENT_MASK GENMASK(8, 5)
#define SC2720_VBG_SEL_1P50_V BIT(6)
#define SC2720_VBG_TEMP_TUNE_MASK GENMASK(4, 3)
#define SC2720_VBG_TEMP_TUNE_REDUCE BIT(3)
#define SC2720_VBG_CONFIG_MASK \
	(SC2720_VBG_SEL_1P50_V | SC2720_VBG_TEMP_TUNE_MASK)
#define SC2720_AUD_POWER                                                \
	(SC2720_AUD_VB_EN | SC2720_AUD_VB_SLEEP_PD | SC2720_AUD_BG_EN | \
	 SC2720_AUD_BIAS_EN)

#define SC2720_PA_OVP_VOLTAGE_MASK GENMASK(9, 7)
#define SC2720_PA_OVP_5P8_V 0U
#define SC2720_PA_SPREAD_EN BIT(7)
#define SC2720_PA_EMI_MASK GENMASK(10, 8)
#define SC2720_PA_CLASS_D_EN BIT(14)
#define SC2720_PA_FREQUENCY_MASK GENMASK(11, 9)
#define SC2720_PA_PROFILE_FREQUENCY_MASK GENMASK(2, 0)
#define SC2720_PA_PROFILE_SPREAD_EN BIT(3)
#define SC2720_PA_PROFILE_CLASS_D_EN BIT(4)
#define SC2720_PA_PROFILE_EMI_MASK GENMASK(7, 5)

#define SC2720_DIG_CLK_6P5M_EN BIT(14)
#define SC2720_ANA_CLK_EN BIT(12)
#define SC2720_AD_CLK_EN BIT(11)
#define SC2720_AD_CLK_RST BIT(10)
#define SC2720_DA_CLK_EN BIT(9)
#define SC2720_DRV_CLK_EN BIT(8)
#define SC2720_PLAYBACK_CLOCKS                                           \
	(SC2720_DIG_CLK_6P5M_EN | SC2720_ANA_CLK_EN | SC2720_DA_CLK_EN | \
	 SC2720_DRV_CLK_EN)

#define SC2720_DCL_EN BIT(6)
#define SC2720_DCL_RST BIT(5)
#define SC2720_DRV_SOFT_EN BIT(1)
#define SC2720_DPOP_AUTO_RST BIT(0)
#define SC2720_DCL_CONTROL                                     \
	(SC2720_DCL_EN | SC2720_DCL_RST | SC2720_DRV_SOFT_EN | \
	 SC2720_DPOP_AUTO_RST)
#define SC2720_AUD_CLK_PN_MASK 0x00ffU
#define SC2720_AUD_CLK_PN_VALUE 0x000dU

#define SC2720_CLK_AUD_6P5M_EN BIT(4)
#define SC2720_CLK_AUD_HID_EN BIT(2)
#define SC2720_CLK_AUD_1K_EN BIT(1)
#define SC2720_CLK_AUD_32K_EN BIT(0)
#define SC2720_CODEC_CLOCKS                               \
	(SC2720_CLK_AUD_6P5M_EN | SC2720_CLK_AUD_HID_EN | \
	 SC2720_CLK_AUD_1K_EN | SC2720_CLK_AUD_32K_EN)
#define SC2720_DAC_EN_L BIT(2)
#define SC2720_DAC_EN_R BIT(4)
#define SC2720_ADC_EN_L BIT(3)
#define SC2720_ADC_EN_R BIT(5)
#define SC2720_ADPGA_BIAS_EN BIT(15)
#define SC2720_ADPGA_BUFFER_EN BIT(14)
#define SC2720_ADPGAL_EN BIT(13)
#define SC2720_ADPGAL_BYPASS_MASK GENMASK(11, 10)
#define SC2720_ADCL_EN BIT(7)
#define SC2720_ADCL_RESET BIT(6)
#define SC2720_HEADMIC_DEPOP BIT(2)
#define SC2720_HEADMIC_DEPOP_VCM BIT(1)
#define SC2720_ADPGAL_GAIN_MASK GENMASK(11, 9)
#define SC2720_ADPGAL_GAIN_DEFAULT 7U
#define SC2720_MIC1_TO_PGAL BIT(3)
#define SC2720_HEADMIC_TO_PGAL BIT(1)
#define SC2720_ADC_INPUT_MIXERS GENMASK(3, 0)
#define SC2720_CAPTURE_CLOCKS \
	(SC2720_DIG_CLK_6P5M_EN | SC2720_ANA_CLK_EN | SC2720_AD_CLK_EN)
#define SC2720_CAPTURE_ANALOG                                               \
	(SC2720_ADPGA_BIAS_EN | SC2720_ADPGA_BUFFER_EN | SC2720_ADPGAL_EN | \
	 SC2720_ADCL_EN)
#define SC2720_DAC_ENABLE (SC2720_DAC_EN_L | SC2720_DAC_EN_R)
#define SC2720_DALR_MIX_MASK GENMASK(3, 2)
#define SC2720_DAS_MIX_MASK GENMASK(1, 0)

#define SC2720_ADVCMI_INT_SEL_MASK GENMASK(13, 12)
#define SC2720_DALR_OFFSET_MASK (BIT(5) | BIT(4) | BIT(3))
#define SC2720_DALR_OFFSET_2 BIT(4)
#define SC2720_DAS_OFFSET_MASK GENMASK(2, 0)
#define SC2720_DAS_OFFSET_2 2U
#define SC2720_DAC_EN_L_ANALOG BIT(12)
#define SC2720_DAC_EN_R_ANALOG BIT(11)
#define SC2720_HPL_DUMMY_LOOP BIT(10)
#define SC2720_HPL_DUMMY_LOOP_END BIT(9)
#define SC2720_HPR_DUMMY_LOOP BIT(8)
#define SC2720_HPR_DUMMY_LOOP_END BIT(7)
#define SC2720_HPL_EN BIT(4)
#define SC2720_HPR_EN BIT(3)
#define SC2720_DAS_OFFSET_EN BIT(11)
#define SC2720_HEADMIC_TO_PA_DEBUG BIT(5)
#define SC2720_HPL_GAIN_SHIFT 4
#define SC2720_HP_VOLUME_DEFAULT 1U
#define SC2720_PA_GAIN_MASK GENMASK(15, 12)
#define SC2720_PA_GAIN_STEP 5U

#define SC2720_HEDET_VREF_EN BIT(11)
#define SC2720_HEDET_V2AD_SCALE BIT(9)
#define SC2720_HEDET_V2I_SEL_MASK GENMASK(3, 0)
#define SC2720_HEDET_V2I_SEL_1_UA 2U
#define SC2720_HEDET_MICDET_REF_SEL_MASK GENMASK(15, 13)
#define SC2720_HEDET_MICDET_REF_SEL_2P6_V 6U
#define SC2720_HEDET_MICDET_HYS_SEL_MASK GENMASK(12, 11)
#define SC2720_HEDET_LDET_REFL_SEL_MASK GENMASK(10, 8)
#define SC2720_HEDET_LDET_REFL_SEL_300_MV 6U
#define SC2720_HEDET_LDET_REFH_SEL_MASK GENMASK(7, 6)
#define SC2720_HEDET_LDET_REFH_SEL_1P7_V 0U
#define SC2720_HEDET_LDET_PU_PD_MASK GENMASK(5, 4)
#define SC2720_HEDET_LDET_PULL_UP 0U
#define SC2720_HEDET_LDET_L_HYS_SEL_MASK GENMASK(3, 2)
#define SC2720_HEDET_LDET_H_HYS_SEL_MASK GENMASK(1, 0)
#define SC2720_HEDET_HYS_SEL_20_MV 1U
#define SC2720_HEDET_BDET_REF_SEL_MASK GENMASK(10, 7)
/* The stock button-detect threshold code. */
#define SC2720_HEDET_BDET_REF_SEL_STOCK 0xaU
#define SC2720_HEDET_BDET_HYS_SEL_MASK GENMASK(6, 5)
#define SC2720_PLGPD_EN BIT(4)
#define SC2720_HPL_EN_D2HDT_EN BIT(2)

#define SC2720_STS2_HARDWARE_CONTROLLED GENMASK(3, 1)
#define SC2720_STS2_RW_MASK 0xebceU
#define SC2720_STS2_START_MASK (SC2720_CALDC_START | SC2720_DEPOP_CHARGE_START)
#define SC2720_STS2_RESTORE_MASK \
	(SC2720_STS2_RW_MASK &   \
	 ~(SC2720_STS2_START_MASK | SC2720_STS2_HARDWARE_CONTROLLED))

#define SC2720_CALDC_EN BIT(14)
#define SC2720_CALDC_ENO BIT(13)
#define SC2720_DCCAL_STS BIT(12)
#define SC2720_HP_DPOP_VALID BIT(10)
#define SC2720_DEPOP_CHARGE_EN BIT(8)
#define SC2720_PLUGIN BIT(7)
#define SC2720_DEPOP_EN BIT(6)
#define SC2720_DEPOP_CHARGE_STS BIT(5)
#define SC2720_RCV_DPOP_VALID BIT(4)
#define SC2720_DCCAL_DONE (SC2720_DCCAL_STS | SC2720_HP_DPOP_VALID)
#define SC2720_DEPOP_CHARGE_DONE \
	(SC2720_DEPOP_CHARGE_STS | SC2720_RCV_DPOP_VALID)

#define SC2720_FAST_CHARGE_STEPS 12U
#define SC2720_DCCAL_ATTEMPTS 20U
#define SC2720_DEPOP_VALID_ATTEMPTS 20U
#define SC2720_DEPOP_CHARGE_ATTEMPTS 30U

static int fast_charge(struct regmap *regmap)
{
	unsigned int i;
	int ret;

	ret = regmap_update_bits(regmap, SC2720_ANA_CDC2, SC2720_DAS_EN, 0);
	if (ret)
		return ret;
	ret = regmap_update_bits(regmap, SC2720_ANA_CDC2, SC2720_PA_EN, 0);
	if (ret)
		return ret;
	ret = regmap_write_bits(regmap, SC2720_ANA_STS2, SC2720_CALDC_ENO,
				SC2720_CALDC_ENO);
	if (ret)
		return ret;
	ret = regmap_update_bits(regmap, SC2720_ANA_STS0, BIT(0), BIT(0));
	if (ret)
		return ret;
	usleep_range(1000, 2000);
	ret = regmap_update_bits(regmap, SC2720_ANA_STS0, BIT(0), 0);
	if (ret)
		return ret;
	for (i = 0; i < SC2720_FAST_CHARGE_STEPS; i++)
		usleep_range(5000, 6000);
	return 0;
}

static int wait_dc_calibration(struct device *dev, struct regmap *regmap)
{
	unsigned int attempt;
	unsigned int value = 0;
	int ret;

	for (attempt = 0; attempt < SC2720_DCCAL_ATTEMPTS; attempt++) {
		ret = regmap_read(regmap, SC2720_ANA_STS2, &value);
		if (ret)
			return ret;
		if ((value & SC2720_DCCAL_DONE) == SC2720_DCCAL_DONE) {
			usleep_range(5000, 6000);
			ret = regmap_read(regmap, SC2720_ANA_STS2, &value);
			if (ret)
				return ret;
			if ((value & SC2720_DCCAL_DONE) == SC2720_DCCAL_DONE)
				return 0;
		}
		usleep_range(15000, 16000);
	}
	dev_err(dev, "headphone DC calibration timed out: ANA_STS2=%#06x\n",
		value);
	return -ETIMEDOUT;
}

static int wait_depop_valid(struct device *dev, struct regmap *regmap)
{
	unsigned int attempt;
	unsigned int value = 0;
	int ret;

	for (attempt = 0; attempt < SC2720_DEPOP_VALID_ATTEMPTS; attempt++) {
		ret = regmap_read(regmap, SC2720_ANA_STS2, &value);
		if (ret)
			return ret;
		if (value & SC2720_HP_DPOP_VALID)
			return 0;
		usleep_range(5000, 6000);
	}
	dev_err(dev, "headphone depop-valid status timed out: ANA_STS2=%#06x\n",
		value);
	return -ETIMEDOUT;
}

static int wait_depop_charge(struct device *dev, struct regmap *regmap)
{
	unsigned int attempt;
	unsigned int value = 0;
	int ret;

	for (attempt = 0; attempt < SC2720_DEPOP_CHARGE_ATTEMPTS; attempt++) {
		ret = regmap_read(regmap, SC2720_ANA_STS2, &value);
		if (ret)
			return ret;
		if ((value & SC2720_DEPOP_CHARGE_DONE) ==
		    SC2720_DEPOP_CHARGE_DONE)
			return 0;
		msleep(20);
	}
	dev_err(dev, "headphone depop charge timed out: ANA_STS2=%#06x\n",
		value);
	return -ETIMEDOUT;
}

int ums9117_sc2720_calibrate_headphones(struct device *dev,
					struct regmap *regmap)
{
	int restore_error = 0;
	unsigned int saved_cdc2;
	unsigned int saved_cdc3;
	int restore_ret;
	int ret;

	ret = regmap_read(regmap, SC2720_ANA_CDC2, &saved_cdc2);
	if (ret)
		return ret;
	ret = regmap_read(regmap, SC2720_ANA_CDC3, &saved_cdc3);
	if (ret)
		return ret;
	ret = regmap_update_bits(regmap, SC2720_ANA_CDC4, SC2720_HP_GAIN_MASK,
				 SC2720_HP_GAIN_MUTE);
	if (ret)
		goto restore_routes;
	ret = regmap_update_bits(regmap, SC2720_ANA_PMU0, SC2720_AUD_BG_EN,
				 SC2720_AUD_BG_EN);
	if (ret)
		goto restore_routes;
	ret = regmap_update_bits(regmap, SC2720_ANA_PMU0, SC2720_AUD_BIAS_EN,
				 SC2720_AUD_BIAS_EN);
	if (ret)
		goto restore_routes;
	ret = regmap_update_bits(regmap, SC2720_ANA_CDC2,
				 SC2720_CDC2_OUTPUT_MASK, 0);
	if (ret)
		goto restore_routes;
	ret = regmap_update_bits(regmap, SC2720_ANA_CDC3, SC2720_DALR_OFFSET_EN,
				 0);
	if (ret)
		goto restore_routes;
	ret = regmap_update_bits(regmap, SC2720_ANA_CDC3, SC2720_DACL_TO_HPL,
				 0);
	if (ret)
		goto restore_routes;
	ret = regmap_update_bits(regmap, SC2720_ANA_CDC3, SC2720_DACR_TO_HPR,
				 0);
	if (ret)
		goto restore_routes;
	ret = regmap_update_bits(regmap, SC2720_ANA_CDC3, SC2720_DACL_TO_RCV,
				 0);
	if (ret)
		goto restore_routes;
	ret = regmap_write(regmap, SC2720_ANA_STS2, 0);
	if (ret)
		goto restore_routes;

	ret = fast_charge(regmap);
	if (ret)
		goto restore_routes;
	usleep_range(5000, 6000);
	ret = regmap_update_bits(regmap, SC2720_ANA_CDC2, SC2720_HP_BUFFER_EN,
				 SC2720_HP_BUFFER_EN);
	if (ret)
		goto restore_routes;
	ret = regmap_write_bits(regmap, SC2720_ANA_STS2, SC2720_CALDC_ENO,
				SC2720_CALDC_ENO);
	if (ret)
		goto restore_routes;
	ret = regmap_write_bits(regmap, SC2720_ANA_STS2, SC2720_CALDC_EN,
				SC2720_CALDC_EN);
	if (ret)
		goto restore_routes;
	ret = regmap_write(regmap, SC2720_ANA_DCL4, 0xffffU);
	if (ret)
		goto restore_routes;
	ret = regmap_write(regmap, SC2720_ANA_DCL6, 0x4cd8U);
	if (ret)
		goto restore_routes;
	ret = regmap_write(regmap, SC2720_ANA_DCL7, 0x2e6cU);
	if (ret)
		goto restore_routes;
	ret = regmap_write(regmap, SC2720_ANA_STS0, 0xa820U);
	if (ret)
		goto restore_routes;
	usleep_range(2000, 3000);
	ret = regmap_write_bits(regmap, SC2720_ANA_STS2, SC2720_CALDC_START, 0);
	if (ret)
		goto restore_routes;
	ret = regmap_write_bits(regmap, SC2720_ANA_STS2, SC2720_CALDC_START,
				SC2720_CALDC_START);
	if (ret)
		goto restore_routes;
	ret = regmap_write(regmap, SC2720_ANA_STS2,
			   SC2720_CALDC_START | SC2720_CALDC_EN |
				   SC2720_CALDC_ENO);
	if (ret)
		goto restore_routes;
	ret = wait_dc_calibration(dev, regmap);
	if (ret)
		goto restore_routes;

	ret = regmap_update_bits(regmap, SC2720_ANA_CDC2,
				 SC2720_CDC2_OUTPUT_MASK, 0);
	if (ret)
		goto restore_routes;
	ret = wait_depop_valid(dev, regmap);
	if (ret)
		goto restore_routes;
	ret = regmap_write_bits(regmap, SC2720_ANA_STS2, SC2720_DEPOP_CHARGE_EN,
				SC2720_DEPOP_CHARGE_EN);
	if (ret)
		goto restore_routes;
	ret = regmap_write_bits(regmap, SC2720_ANA_STS2, SC2720_PLUGIN,
				SC2720_PLUGIN);
	if (ret)
		goto restore_routes;
	ret = regmap_write_bits(regmap, SC2720_ANA_STS2, SC2720_DEPOP_EN,
				SC2720_DEPOP_EN);
	if (ret)
		goto restore_routes;
	usleep_range(2000, 3000);
	ret = regmap_write_bits(regmap, SC2720_ANA_STS2,
				SC2720_DEPOP_CHARGE_START,
				SC2720_DEPOP_CHARGE_START);
	if (ret)
		goto restore_routes;
	ret = wait_depop_charge(dev, regmap);

restore_routes:
	restore_ret = regmap_update_bits(regmap, SC2720_ANA_CDC2,
					 SC2720_CDC2_OUTPUT_MASK, saved_cdc2);
	restore_error = restore_error ?: restore_ret;
	restore_ret = regmap_update_bits(
		regmap, SC2720_ANA_CDC3,
		SC2720_DALR_OFFSET_EN | SC2720_CDC3_OUTPUT_MIXERS, saved_cdc3);
	restore_error = restore_error ?: restore_ret;
	if (!restore_error)
		return ret;
	if (ret) {
		dev_err(dev,
			"cannot restore codec routes after headphone calibration error: %pe\n",
			ERR_PTR(restore_error));
		return ret;
	}
	return restore_error;
}
static int
ums9117_sc2720_codec_close_headphones(struct ums9117_sc2720_codec *codec)
{
	int first_error = 0;
	int ret;

	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC4,
				 SC2720_HP_GAIN_MASK, SC2720_HP_GAIN_MUTE);
	first_error = first_error ?: ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC3,
				 SC2720_DACL_TO_HPL, 0);
	first_error = first_error ?: ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC3,
				 SC2720_DACR_TO_HPR, 0);
	first_error = first_error ?: ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_HPL_DUMMY_LOOP_END, 0);
	first_error = first_error ?: ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_HPR_DUMMY_LOOP_END, 0);
	first_error = first_error ?: ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2, SC2720_HPL_EN,
				 0);
	first_error = first_error ?: ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2, SC2720_HPR_EN,
				 0);
	first_error = first_error ?: ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_HP_BUFFER_EN, 0);
	first_error = first_error ?: ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_DAC_EN_L_ANALOG, 0);
	first_error = first_error ?: ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_DAC_EN_R_ANALOG, 0);
	first_error = first_error ?: ret;
	return first_error;
}

static int ums9117_sc2720_codec_pulse(struct ums9117_sc2720_codec *codec,
				      u32 offset, u16 mask)
{
	int ret;

	ret = regmap_update_bits(codec->regmap, offset, mask, mask);
	if (ret)
		return ret;
	udelay(1);
	return regmap_update_bits(codec->regmap, offset, mask, 0);
}

static int ums9117_sc2720_codec_power_up(struct ums9117_sc2720_codec *codec)
{
	int ret;

	ret = regmap_update_bits(codec->regmap, SC2720_MODULE_EN0,
				 SC2720_AUD_MODULE_EN, SC2720_AUD_MODULE_EN);
	if (ret)
		return ret;
	if (!codec->capture_dirty) {
		ret = ums9117_sc2720_codec_pulse(codec, SC2720_SOFT_RST0,
						 SC2720_AUD_RESETS);
		if (ret)
			return ret;
	}
	ret = regmap_update_bits(codec->regmap, SC2720_ARM_CLK_EN0,
				 SC2720_AUD_IF_CLOCKS, SC2720_AUD_IF_CLOCKS);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_AUD_CFGA_CLK_EN,
				 SC2720_CLK_AUD_HID_EN, SC2720_CLK_AUD_HID_EN);
	if (ret)
		return ret;
	/* Configure the soft driver before its VB supply is enabled. */
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_DCL0,
				 SC2720_DRV_SOFT_EN, SC2720_DRV_SOFT_EN);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_DCL0, SC2720_DCL_EN,
				 SC2720_DCL_EN);
	if (ret)
		return ret;
	if (!codec->capture_dirty) {
		ret = regmap_update_bits(
			codec->regmap, SC2720_ANA_PMU0, SC2720_VBG_CONFIG_MASK,
			SC2720_VBG_SEL_1P50_V |
				FIELD_PREP(SC2720_VBG_TEMP_TUNE_MASK, 1));
		if (ret)
			return ret;
		ret = regmap_update_bits(codec->regmap, SC2720_ANA_PMU0,
					 SC2720_AUD_VB_SLEEP_PD, 0);
		if (ret)
			return ret;
	}
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_PMU0,
				 SC2720_AUD_VB_EN, SC2720_AUD_VB_EN);
	if (ret)
		return ret;
	usleep_range(1000, 2000);
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CLK0,
				 SC2720_DIG_CLK_6P5M_EN | SC2720_ANA_CLK_EN,
				 SC2720_DIG_CLK_6P5M_EN | SC2720_ANA_CLK_EN);
	if (ret)
		return ret;
	if (!codec->capture_dirty) {
		ret = ums9117_sc2720_codec_pulse(codec, SC2720_ANA_CLK0,
						 SC2720_AD_CLK_RST);
		if (ret)
			return ret;
	}
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CLK0,
				 SC2720_DA_CLK_EN | SC2720_DRV_CLK_EN,
				 SC2720_DA_CLK_EN | SC2720_DRV_CLK_EN);
	if (ret)
		return ret;
	ret = ums9117_sc2720_codec_pulse(codec, SC2720_ANA_DCL0,
					 SC2720_DCL_RST);
	if (ret)
		return ret;
	ret = ums9117_sc2720_codec_pulse(codec, SC2720_ANA_DCL0,
					 SC2720_DPOP_AUTO_RST);
	if (ret)
		return ret;
	if (!codec->capture_dirty) {
		ret = regmap_update_bits(codec->regmap, SC2720_ANA_CLK1,
					 SC2720_AUD_CLK_PN_MASK,
					 SC2720_AUD_CLK_PN_VALUE);
		if (ret)
			return ret;
	}
	ret = regmap_update_bits(codec->regmap, SC2720_AUD_CFGA_CLK_EN,
				 SC2720_CODEC_CLOCKS, SC2720_CODEC_CLOCKS);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_PMU0,
				 SC2720_AUD_BG_EN | SC2720_AUD_BIAS_EN,
				 SC2720_AUD_BG_EN | SC2720_AUD_BIAS_EN);
	if (ret)
		return ret;
	if (!codec->capture_dirty) {
		ret = regmap_update_bits(codec->regmap, SC2720_ANA_PMU0,
					 SC2720_AUD_VB_SLEEP_PD,
					 SC2720_AUD_VB_SLEEP_PD);
		if (ret)
			return ret;
	}
	usleep_range(5000, 6000);

	ret = regmap_update_bits(codec->regmap, SC2720_AUDIO_CTRL0,
				 SC2720_AUD_IF_TX_INVERT,
				 SC2720_AUD_IF_TX_INVERT);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_AUD_CFGA_ANA_ET2,
				 SC2720_DALR_MIX_MASK, 0);
	if (ret)
		return ret;
	if (!codec->capture_dirty) {
		ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC1,
					 SC2720_ADVCMI_INT_SEL_MASK, 0);
		if (ret)
			return ret;
	}
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC1,
				 SC2720_DALR_OFFSET_MASK, SC2720_DALR_OFFSET_2);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC3,
				 SC2720_DALR_OFFSET_EN, SC2720_DALR_OFFSET_EN);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_AUD_CFGA_LP_MODULE_CTRL,
				 SC2720_DAC_ENABLE, SC2720_DAC_ENABLE);
	if (ret)
		return ret;
	return 0;
}
static int
ums9117_sc2720_codec_open_headphones(struct ums9117_sc2720_codec *codec)
{
	int ret;

	msleep(80);
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2, SC2720_HPL_EN,
				 SC2720_HPL_EN);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2, SC2720_HPR_EN,
				 SC2720_HPR_EN);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_HP_BUFFER_EN, SC2720_HP_BUFFER_EN);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_HPL_DUMMY_LOOP, SC2720_HPL_DUMMY_LOOP);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_HPR_DUMMY_LOOP, SC2720_HPR_DUMMY_LOOP);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_HPL_DUMMY_LOOP_END, 0);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_HPR_DUMMY_LOOP_END, 0);
	if (ret)
		return ret;
	usleep_range(1000, 2000);
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_HPL_DUMMY_LOOP, 0);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_HPR_DUMMY_LOOP, 0);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_HPL_DUMMY_LOOP_END,
				 SC2720_HPL_DUMMY_LOOP_END);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_HPR_DUMMY_LOOP_END,
				 SC2720_HPR_DUMMY_LOOP_END);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_DAC_EN_L_ANALOG,
				 SC2720_DAC_EN_L_ANALOG);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC2,
				 SC2720_DAC_EN_R_ANALOG,
				 SC2720_DAC_EN_R_ANALOG);
	if (ret)
		return ret;
	ret = regmap_update_bits(codec->regmap, SC2720_ANA_CDC3,
				 SC2720_DACL_TO_HPL, SC2720_DACL_TO_HPL);
	if (ret)
		return ret;
	return regmap_update_bits(codec->regmap, SC2720_ANA_CDC3,
				  SC2720_DACR_TO_HPR, SC2720_DACR_TO_HPR);
}

