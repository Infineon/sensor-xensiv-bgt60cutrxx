/**
 * @file xensiv_bgt60cutrxx_mtb_pdl.c
 * @brief Implementation file for XENSIV BGT60CUTRxx sensor integration with PSoC Edge through the PDL.
 *
 * This file contains the implementation of functions and macros required for
 * integrating the XENSIV BGT60CUTRxx sensor with PSoC MCUs built with COMPONENT_MTB_HAL,
 * for example PSoC Edge. xensiv_bgt60cutrxx_mtb_hal.c implements the same interface with the
 * cyhal HAL for the other PSoC MCUs.
 *
 * @note Ensure that the correct file path is used when including this file in your project.
 */

#ifdef COMPONENT_MTB_HAL

/*******************************************************************************
* Header Files
*******************************************************************************/
#include <stdint.h>
#include <inttypes.h>
#include "cy_pdl.h"
/**
 * Macro to enable or disable debug print statements
 * If the macro DEBUG_PRINT_DISABLE is defined, then no code will be generated for the debug_print macro.
 * If the macro DEBUG_PRINT_ENABLE is defined, then printf and retarget io will be used  for printing debug messages.
 *
 * Note: the DEBUG_PRINT_ENABLE macro is usually defined in the Makefile of the application if debug printing is
 * desired.
 */
#ifdef DEBUG_PRINT_ENABLE
#include "cy_retarget_io.h"
#endif
#include "xensiv_bgt60cutrxx_mtb.h"
#include "xensiv_bgt60cutrxx_platform.h"
#include "xensiv_bgt60cutrxx_regs.h"

/*******************************************************************************
* Macros
*******************************************************************************/
#define GPIO_LOW                    (0U)
#define GPIO_HIGH                   (1U)

/*******************************************************************************
* Global Variables
*******************************************************************************/

// ponytail: one SPI controller per build, because the SCB interrupt service routine takes no
// argument; a second sensor needs its own context and routine
static cy_stc_scb_spi_context_t spi_context;
static CySCB_Type* spi_scb_inst = NULL;

/*******************************************************************************
* Function Definitions
*******************************************************************************/

static void xensiv_bgt60cutrxx_platform_spi_interrupt(void);
static int32_t xensiv_bgt60cutrxx_platform_gpio_init(const xensiv_bgt60cutrxx_mtb_iface_config_t* config);
static int32_t xensiv_bgt60cutrxx_platform_spi_init(xensiv_bgt60cutrxx_mtb_iface_t* mcu_iface,
                                                    const xensiv_bgt60cutrxx_mtb_iface_config_t* config);


/**
 * @brief Services the interrupt of the SPI controller set up by xensiv_bgt60cutrxx_platform_open().
 */
static void xensiv_bgt60cutrxx_platform_spi_interrupt(void)
{
    Cy_SCB_SPI_Interrupt(spi_scb_inst, &spi_context);
}


/**
 * @brief Initializes the XENSIV BGT60CUTRxx platform GPIO pins.
 *
 * This function initializes the SPI chip select pin and the reset pin of the XENSIV BGT60CUTRxx
 * sensor as strong-drive outputs that start high.
 *
 * @param config Pointer to the configuration structure containing pin definitions and settings.
 * @return int32_t Returns XENSIV_BGT60CUTRXX_STATUS_OK (0).
 */
static int32_t xensiv_bgt60cutrxx_platform_gpio_init(const xensiv_bgt60cutrxx_mtb_iface_config_t* config)
{
    CY_ASSERT(config->sel_port != NULL);
    CY_ASSERT(config->rst_port != NULL);

    Cy_GPIO_Pin_FastInit(config->sel_port, config->sel_pin, CY_GPIO_DM_STRONG_IN_OFF, GPIO_HIGH, HSIOM_SEL_GPIO);
    Cy_GPIO_Pin_FastInit(config->rst_port, config->rst_pin, CY_GPIO_DM_STRONG_IN_OFF, GPIO_HIGH, HSIOM_SEL_GPIO);

    return XENSIV_BGT60CUTRXX_STATUS_OK;
}


/**
 * @brief Initializes the XENSIV BGT60CUTRxx platform SPI interface.
 *
 * This function initializes and enables the SPI controller for the XENSIV BGT60CUTRxx sensor,
 * registers its interrupt, and reduces the drive strength of the SPI MOSI and clock pins.
 *
 * @param mcu_iface Pointer to the MCU interface.
 * @param config Pointer to the configuration structure containing pin definitions and settings.
 * @return int32_t Returns XENSIV_BGT60CUTRXX_STATUS_OK (0) on success, otherwise returns
 *                 XENSIV_BGT60CUTRXX_STATUS_SPI_ERROR.
 */
static int32_t xensiv_bgt60cutrxx_platform_spi_init(xensiv_bgt60cutrxx_mtb_iface_t* mcu_iface,
                                                    const xensiv_bgt60cutrxx_mtb_iface_config_t* config)
{
    CY_ASSERT(config->scb_inst != NULL);
    CY_ASSERT(config->spi_config != NULL);

    if (CY_SCB_SPI_SUCCESS != Cy_SCB_SPI_Init(config->scb_inst, config->spi_config, &spi_context))
    {
        DEBUG_PRINT("Error initializing SPI\n");
        return XENSIV_BGT60CUTRXX_STATUS_SPI_ERROR;
    }

    spi_scb_inst = config->scb_inst;

    const cy_stc_sysint_t spi_irq_cfg =
    {
        .intrSrc      = config->spi_irq_num,
        .intrPriority = config->spi_irq_priority,
    };
    if (CY_SYSINT_SUCCESS != Cy_SysInt_Init(&spi_irq_cfg, &xensiv_bgt60cutrxx_platform_spi_interrupt))
    {
        DEBUG_PRINT("Error initializing the SPI interrupt\n");
        return XENSIV_BGT60CUTRXX_STATUS_SPI_ERROR;
    }
    NVIC_EnableIRQ(config->spi_irq_num);

    /* Set active target select to line 0 */
    Cy_SCB_SPI_SetActiveSlaveSelect(config->scb_inst, CY_SCB_SPI_SLAVE_SELECT0);
    /* Enable SPI Controller block. */
    Cy_SCB_SPI_Enable(config->scb_inst);

    mcu_iface->scb_inst = config->scb_inst;
    mcu_iface->spi = &spi_context;
    mcu_iface->sel_port = config->sel_port;
    mcu_iface->sel_pin = config->sel_pin;
    mcu_iface->rst_port = config->rst_port;
    mcu_iface->rst_pin = config->rst_pin;
    mcu_iface->irq_port = config->irq_port;
    mcu_iface->irq_pin = config->irq_pin;
    mcu_iface->irq_num = config->irq_num;

    /* Reduce drive strength to improve EMI */
    if (config->mosi_port != NULL)
    {
        Cy_GPIO_SetSlewRate(config->mosi_port, config->mosi_pin, CY_GPIO_SLEW_FAST);
        Cy_GPIO_SetDriveSel(config->mosi_port, config->mosi_pin, CY_GPIO_DRIVE_1_8);
    }
    if (config->clk_port != NULL)
    {
        Cy_GPIO_SetSlewRate(config->clk_port, config->clk_pin, CY_GPIO_SLEW_FAST);
        Cy_GPIO_SetDriveSel(config->clk_port, config->clk_pin, CY_GPIO_DRIVE_1_8);
    }

    return XENSIV_BGT60CUTRXX_STATUS_OK;
}


/*******************************************************************************
 * Public interface implementation
 ********************************************************************************/

int32_t xensiv_bgt60cutrxx_platform_open(xensiv_bgt60cutrxx_mtb_iface_t* mcu_iface,
                                         xensiv_bgt60cutrxx_mtb_iface_config_t* config)
{
    CY_ASSERT(mcu_iface != NULL);
    CY_ASSERT(config != NULL);

    int32_t result;

    result = xensiv_bgt60cutrxx_platform_gpio_init(config);
    if (XENSIV_BGT60CUTRXX_STATUS_OK != result)
    {
        DEBUG_PRINT("Error initializing platform GPIOs\n");
        return result;
    }

    result = xensiv_bgt60cutrxx_platform_spi_init(mcu_iface, config);
    if (XENSIV_BGT60CUTRXX_STATUS_OK != result)
    {
        DEBUG_PRINT("Error initializing platform SPI\n");
    }

    return result;
}


int32_t xensiv_bgt60cutrxx_platform_init(xensiv_bgt60cutrxx_mtb_t* radar_sensor,
                                         xensiv_bgt60cutrxx_mtb_iface_config_t* config,
                                         const uint32_t register_list[][2],
                                         uint32_t register_list_len,
                                         xensiv_bgt60cutrxx_power_mode_t power_mode,
                                         bool deepsleep_after_calibration)
{
    cy_rslt_t result;

    (void)config;

    Cy_SCB_SPI_Interrupt(radar_sensor->iface.scb_inst, radar_sensor->iface.spi);
    // we have a 80MHz crystal on the board
    // and the VDDIO voltage level of the sensor is 1.8V
    result = xensiv_bgt60cutrxx_init(&radar_sensor->dev, &radar_sensor->iface, BGT60CUTRXX_CLK_80MHZ,
                                     BGT60CUTRXX_IO_LEVEL_1V8, power_mode, deepsleep_after_calibration);

    if (XENSIV_BGT60CUTRXX_STATUS_OK != result)
    {
        DEBUG_PRINT("xensiv_bgt60cutrxx_init failed\n");
        return result;
    }

    result = xensiv_bgt60cutrxx_detect_device(&radar_sensor->dev);
    if (XENSIV_BGT60CUTRXX_STATUS_OK != result)
    {
        DEBUG_PRINT("xensiv_bgt60cutrxx_detect_device failed\n");
        return result;
    }
    /* Write the given register list to the sensor */
    result = xensiv_bgt60cutrxx_config(&radar_sensor->dev, register_list, register_list_len);
    if (XENSIV_BGT60CUTRXX_STATUS_OK != result)
    {
        DEBUG_PRINT("xensiv_bgt60cutrxx_config failed\n");
        return result;
    }
    DEBUG_PRINT("XENSIV radar configuration done\n");

    if (radar_sensor->dev.power_mode == DEEP_SLEEP_MODE)
    {
        // disable XOSC if the seq 0, 1, 2 are done
        // keep the xosc active when seq3 is done
        uint32_t value = 0;
        value = BGT60CUTR13B_CLK_WUC_SEQ3_DONE_ACTIVE << BGT60CUTR13B_CLK_WUC_SEQ3_DONE_pos;
        result = xensiv_bgt60cutrxx_set_reg(&radar_sensor->dev, BGT60CUTR13B_REG_CLK_WUC, value);
        if (XENSIV_BGT60CUTRXX_STATUS_OK != result)
        {
            DEBUG_PRINT("xensiv_bgt60cutrxx deep sleep failed\n");
            return result;
        }
    }

    /* Perform ADC calibration */
    result = xensiv_bgt60cutrxx_perform_adc_calibration(&radar_sensor->dev);
    if (XENSIV_BGT60CUTRXX_STATUS_OK != result)
    {
        uint32_t adc_err;
        xensiv_bgt60cutrxx_get_reg(&radar_sensor->dev, BGT60CUTR13B_REG_ADC_ERR_CTRL, &adc_err);
        DEBUG_PRINT("xensiv_bgt60cutrxx_perform_adc_calibration error: 0x%08" PRIX32 "\n", adc_err);
        return result;
    }
    // deactivate the xosc in case of power down mode is enabled and if deep sleep is requested after calibration is
    // done
    if ((radar_sensor->dev.power_mode == DEEP_SLEEP_MODE) && radar_sensor->dev.deepsleep_after_calibration)
    {
        result = xensiv_bgt60cutrxx_set_xosc(&radar_sensor->dev, XENSIV_BGT60CUTRXX_XOSC_POWER_DOWN);
        if (result != XENSIV_BGT60CUTRXX_STATUS_OK)
        {
            DEBUG_PRINT("Error setting XOSC %" PRId32 "\n", result);
            return result;
        }
        DEBUG_PRINT("XOSC power down %" PRId32 "\n", result);
    }

    return XENSIV_BGT60CUTRXX_STATUS_OK;
}


int32_t xensiv_bgt60cutrxx_platform_irq_init(xensiv_bgt60cutrxx_mtb_t* radar_sensor,
                                             xensiv_bgt60cutrxx_mtb_iface_config_t* config,
                                             xensiv_bgt60cutrxx_mtb_irq_callback_t callback,
                                             void* callback_arg)
{
    CY_ASSERT(radar_sensor != NULL);
    CY_ASSERT(config != NULL);
    CY_ASSERT(callback != NULL);

    (void)callback_arg;

    const xensiv_bgt60cutrxx_mtb_iface_t* iface = &radar_sensor->iface;
    const cy_stc_sysint_t irq_cfg =
    {
        .intrSrc      = (IRQn_Type)iface->irq_num,
        .intrPriority = config->irq_priority,
    };

    Cy_GPIO_ClearInterrupt(iface->irq_port, iface->irq_pin);
    Cy_GPIO_Pin_FastInit(iface->irq_port, iface->irq_pin, CY_GPIO_DM_PULLDOWN, GPIO_LOW,
                         HSIOM_SEL_GPIO);
    Cy_GPIO_SetInterruptEdge(iface->irq_port, iface->irq_pin, CY_GPIO_INTR_RISING);
    Cy_GPIO_SetInterruptMask(iface->irq_port, iface->irq_pin, 1U);

    if (CY_SYSINT_SUCCESS != Cy_SysInt_Init(&irq_cfg, callback))
    {
        DEBUG_PRINT("Error initializing the radar interrupt\n");
        return XENSIV_BGT60CUTRXX_STATUS_DEV_ERROR;
    }

    NVIC_ClearPendingIRQ(irq_cfg.intrSrc);
    NVIC_EnableIRQ(irq_cfg.intrSrc);

    Cy_GPIO_ClearInterrupt(iface->irq_port, iface->irq_pin);
    NVIC_ClearPendingIRQ(irq_cfg.intrSrc);

    return XENSIV_BGT60CUTRXX_STATUS_OK;
}


/*******************************************************************************
 * Platform functions implementation
 ********************************************************************************/
void xensiv_bgt60cutrxx_platform_delay(uint32_t ms)
{
    Cy_SysLib_Delay(ms);
}


void xensiv_bgt60cutrxx_platform_delay_us(uint32_t us)
{
    Cy_SysLib_DelayUs(us);
}


void xensiv_bgt60cutrxx_platform_rst_set(const void* iface, bool val)
{
    CY_ASSERT(iface != NULL);
    const xensiv_bgt60cutrxx_mtb_iface_t* mcu_iface = iface;
    Cy_GPIO_Write(mcu_iface->rst_port, mcu_iface->rst_pin, val);
}


void xensiv_bgt60cutrxx_platform_spi_cs_set(const void* iface, bool val)
{
    CY_ASSERT(iface != NULL);
    const xensiv_bgt60cutrxx_mtb_iface_t* mcu_iface = iface;
    Cy_GPIO_Write(mcu_iface->sel_port, mcu_iface->sel_pin, val);
}


int32_t xensiv_bgt60cutrxx_platform_spi_read_block(void* iface, const uint16_t* txd, uint16_t* rxd, uint32_t len)
{
    int32_t result = XENSIV_BGT60CUTRXX_STATUS_OK;

    result = xensiv_bgt60cutrxx_platform_spi_transfer16(iface, txd, NULL, 2);
    if (XENSIV_BGT60CUTRXX_STATUS_OK == result)
    {
        result = xensiv_bgt60cutrxx_platform_spi_transfer16(iface, NULL, rxd, len);
    }
    return result;
}


int32_t xensiv_bgt60cutrxx_platform_spi_transfer16(void* iface, const uint16_t* txd, uint16_t* rxd, uint32_t len)
{
    xensiv_bgt60cutrxx_mtb_iface_t* mcu_iface = (xensiv_bgt60cutrxx_mtb_iface_t*)iface;

    /* MISRA 11.8: Cy_SCB_SPI_Transfer does not modify txd, but API doesn't use const */
    uint16_t* txd_non_const = (uint16_t*)(uintptr_t)txd;
    cy_en_scb_spi_status_t status = Cy_SCB_SPI_Transfer(mcu_iface->scb_inst, txd_non_const, rxd, len, mcu_iface->spi);


    if (CY_SCB_SPI_SUCCESS == status)
    {
        while (0UL !=
               (CY_SCB_SPI_TRANSFER_ACTIVE &
                Cy_SCB_SPI_GetTransferStatus(mcu_iface->scb_inst, mcu_iface->spi)))
        {
        }
    }

    return ((CY_SCB_SPI_SUCCESS == status) ?
            XENSIV_BGT60CUTRXX_STATUS_OK :
            XENSIV_BGT60CUTRXX_STATUS_SPI_ERROR);
}


#endif /* ifdef COMPONENT_MTB_HAL */
