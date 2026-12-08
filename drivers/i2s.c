#include <stdint.h>
#include "pulp.h"

#if ((ARCHI_UDMA_NB_I2S) > 0)
static L2_DATA i2s_t __i2s[ARCHI_UDMA_NB_I2S];
#else
/*
  * at-least allocate 1 element
  *   FIXME: we should not allocated anything if hardware is not exist
  *          to reserve memory
  */
static L2_DATA i2s_t __i2s[1];
#endif

static inline int __i2s_id(int periph_id)
{
    return periph_id - ARCHI_UDMA_I2S_ID(0);
}

static inline uint32_t udma_i2s_addr(int itf)
{
  return ARCHI_UDMA_ADDR + UDMA_PERIPH_OFFSET(ARCHI_UDMA_I2S_ID(itf));
}

i2s_t *i2s_open(i2s_conf_t *conf) 
{
  if (conf == NULL) return NULL;

  if (conf->id < 0 || conf->id >= ARCHI_UDMA_NB_I2S) return NULL;

  int periph_freq = pos_freq_domains[PI_FREQ_DOMAIN_PERIPH];

  int periph_id = ARCHI_UDMA_I2S_ID(conf->id);

  int i2s_freq = conf->frequency;
  if (conf->pdm) i2s_freq *= (1<<conf->decimation_log2);
  else if (conf->dual) i2s_freq *= conf->width * 2;
  else i2s_freq *= conf->width * 2;   // 1 frame = slot L + slot R (hanya SD0)

  if (periph_freq < i2s_freq*2) return NULL;

  i2s_t *i2s = &__i2s[__i2s_id(periph_id)];

  i2s->periph_id = periph_id;
  i2s->i2s_freq = i2s_freq;
  i2s->pdm = conf->pdm;
  i2s->decimation_log2 = conf->decimation_log2;
  i2s->udma_channel = UDMA_EVENT_ID(periph_id);
  i2s->i2s_id = conf->id;
  i2s->dual = conf->dual;
  i2s->width = conf->width;
  i2s->running = 0;

  i2s->channels = conf->channels;

  plp_udma_cg_set(plp_udma_cg_get() | (1<<periph_id));
  soc_eu_fcEventMask_setEvent(i2s->udma_channel);
  soc_eu_fcEventMask_setEvent(i2s->udma_channel + 1);

  int shift = 10 - i2s->decimation_log2;
  if (shift > 7) shift = 7;

  int mode = 0;
  int pdm_mode = mode == 0 && i2s->dual ? 1 : mode;

  if (conf->pdm)
  {
    udma_i2s_i2s_pdm_setup_set(
      udma_i2s_addr(0),
      UDMA_I2S_I2S_PDM_SETUP_PDM_SHIFT(shift)                              |
      UDMA_I2S_I2S_PDM_SETUP_PDM_DECIMATION((1<<i2s->decimation_log2)-1)   |
      UDMA_I2S_I2S_PDM_SETUP_PDM_MODE(pdm_mode)                            |
      UDMA_I2S_I2S_PDM_SETUP_PDM_EN(1)
    );
  }
  else
  {
    udma_i2s_i2s_pdm_setup_set(    
      udma_i2s_addr(0),
      UDMA_I2S_I2S_PDM_SETUP_PDM_EN(0)
    );
  }

  return i2s;
}

void i2s_close(i2s_t *i2s) {
  if (i2s != NULL) {
    plp_udma_cg_set(plp_udma_cg_get() & ~(1<<i2s->periph_id));
  }
}

void i2s_start(i2s_t *i2s) {
  int periph_freq = pos_freq_domains[PI_FREQ_DOMAIN_PERIPH];
  int div = periph_freq / i2s->i2s_freq;

  int hw_div = (div - 1) >> 1;

  udma_i2s_i2s_slv_setup_set(
    udma_i2s_addr(i2s->i2s_id),
    UDMA_I2S_I2S_SLV_SETUP_SLAVE_WORDS(i2s->channels - 1)             |
    UDMA_I2S_I2S_SLV_SETUP_SLAVE_BITS(i2s->width-1)             |
    UDMA_I2S_I2S_SLV_SETUP_SLAVE_LSB(0)               |
    UDMA_I2S_I2S_SLV_SETUP_SLAVE_2CH(i2s->dual)       |
    UDMA_I2S_I2S_SLV_SETUP_SLAVE_EN(1)
  );

  udma_i2s_i2s_clkcfg_setup_set(
    udma_i2s_addr(i2s->i2s_id),
    UDMA_I2S_I2S_CLKCFG_SETUP_SLAVE_CLK_DIV(hw_div & 0xff) |
    UDMA_I2S_I2S_CLKCFG_SETUP_COMMON_CLK_DIV(hw_div >> 8)  |
    UDMA_I2S_I2S_CLKCFG_SETUP_SLAVE_CLK_EN(1)              |
    UDMA_I2S_I2S_CLKCFG_SETUP_PDM_CLK_EN(i2s->pdm)                |
    UDMA_I2S_I2S_CLKCFG_SETUP_SLAVE_NUM(1)
  );
}

void i2s_stop(i2s_t *i2s) {
  udma_i2s_i2s_clkcfg_setup_set(
    udma_i2s_addr(i2s->i2s_id),
    UDMA_I2S_I2S_CLKCFG_SETUP_SLAVE_CLK_DIV(0) |
    UDMA_I2S_I2S_CLKCFG_SETUP_COMMON_CLK_DIV(0)  |
    UDMA_I2S_I2S_CLKCFG_SETUP_SLAVE_CLK_EN(0)              |
    UDMA_I2S_I2S_CLKCFG_SETUP_PDM_CLK_EN(0)                |
    UDMA_I2S_I2S_CLKCFG_SETUP_SLAVE_NUM(1)
  );
}

void i2s_capture(i2s_t *i2s, void *buffer, size_t size)
{
  plp_udma_enqueue(udma_i2s_addr(i2s->i2s_id), (unsigned int)buffer, size, UDMA_CHANNEL_CFG_EN | UDMA_CHANNEL_CFG_SIZE_32);
}

void i2s_wait(i2s_t *i2s) {
    while (plp_udma_busy(udma_i2s_addr(i2s->i2s_id)));
}

void i2s_conf_init(i2s_conf_t *conf) {
  conf->frequency = 44100;
  conf->decimation_log2 = 8;
  conf->pdm = 0;
  conf->dual = 0;
  conf->width = 16;
  conf->id = -1;
  conf->channels = 1;
}