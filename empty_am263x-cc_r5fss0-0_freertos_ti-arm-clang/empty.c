#include <stdint.h>
#include <stdio.h>
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>
#include <semphr.h>

#include <drivers/gpio.h>
#include <drivers/rti.h>
#include <drivers/adc.h>
#include <drivers/uart.h>

#include <kernel/dpl/AddrTranslateP.h>
#include <kernel/dpl/DebugP.h>

#include "ti_drivers_config.h"
#include "ti_drivers_open_close.h"
#include "ti_board_open_close.h"


#define LED_ON              (0x01U)
#define LED_OFF             (0x00U)
#define LED_BLINK_COUNT     (10U)
#define UART_TX_BUFFER_SIZE (64U)


volatile uint32_t gLedState;
volatile uint32_t gBlinkCount;
volatile uint32_t gAdcRequest;

uint32_t gpioBaseAddr;
uint32_t pinNum;

const uint32_t adcBaseAddr = CONFIG_ADC0_BASE_ADDR;

#define ADC_QUEUE_LENGTH   (10U)
#define ADC_QUEUE_ITEM_SIZE (sizeof(uint32_t))

StaticQueue_t gAdcQueueObj;
QueueHandle_t gAdcQueue;

uint8_t gAdcQueueStorage[
    ADC_QUEUE_LENGTH * ADC_QUEUE_ITEM_SIZE
];


#define LOGGER_TASK_PRI   (2U)
#define LOGGER_TASK_SIZE  (1024U)

StackType_t gLoggerTaskStack[LOGGER_TASK_SIZE]
    __attribute__((aligned(32)));

StaticTask_t gLoggerTaskObj;
TaskHandle_t gLoggerTask;

#define SAMPLER_TASK_PRI   (3U)
#define SAMPLER_TASK_SIZE  (1024U)

StackType_t gSamplerTaskStack[SAMPLER_TASK_SIZE]
    __attribute__((aligned(32)));

StaticTask_t gSamplerTaskObj;
TaskHandle_t gSamplerTask;


void uartPrintAdcValue(
    UART_Transaction *uartTransaction,
    uint32_t adcValue
)
{
    char uartTxBuffer[UART_TX_BUFFER_SIZE];
    int32_t messageLength;

    messageLength = snprintf(
        uartTxBuffer,
        UART_TX_BUFFER_SIZE,
        "[ADC Test] Result : %u\r\n",
        adcValue
    );

    if (messageLength > 0)
    {
        uartTransaction->buf =
            (void *)uartTxBuffer;

        uartTransaction->count =
            (uint32_t)messageLength;

        UART_write(
            gUartHandle[CONFIG_UART_CONSOLE],
            uartTransaction
        );
    }
}

void loggerTask(void *args)
{
    uint32_t adcValue;
    UART_Transaction uartTransaction;

    (void)args;

    UART_Transaction_init(
        &uartTransaction
    );

    while (1)
    {
        if (xQueueReceive(
                gAdcQueue,
                &adcValue,
                portMAX_DELAY
            ) == pdPASS)
        {
            uartPrintAdcValue(
                &uartTransaction,
                adcValue
            );
        }
    }
}

void samplerTask(void *args)
{
    uint32_t adcValue;

    (void)args;

    while (1)
    {
        if (gAdcRequest == 1U)
        {
            gAdcRequest = 0U;

            ADC_clearInterruptStatus(
                adcBaseAddr,
                ADC_INT_NUMBER1
            );

            ADC_forceSOC(
                adcBaseAddr,
                ADC_SOC_NUMBER0
            );

            while (ADC_getInterruptStatus(
                       adcBaseAddr,
                       ADC_INT_NUMBER1
                   ) == false)
            {

            }

            adcValue = ADC_readResult(
                CONFIG_ADC0_RESULT_BASE_ADDR,
                ADC_SOC_NUMBER0
            );

            ADC_clearInterruptStatus(
                adcBaseAddr,
                ADC_INT_NUMBER1
            );

            if (xQueueSend(
                    gAdcQueue,
                    &adcValue,
                    portMAX_DELAY
                ) != pdPASS)
            {
                DebugP_log(
                    "[ADC Test] Queue Send Failed\r\n"
                );
            }

            if (gBlinkCount >= LED_BLINK_COUNT)
            {
                break;
            }
        }

        vTaskDelay(pdMS_TO_TICKS(1U));
    }

    (void)RTI_counterDisable(
        CONFIG_RTI0_BASE_ADDR,
        RTI_TMR_CNT_BLK_INDEX_0
    );

    DebugP_log(
        "[RTI LED Blink Test] Timer Stopped ...\r\n"
    );

    DebugP_log(
        "[RTI LED Blink Test] Passed!!\r\n"
    );

    vTaskDelete(NULL);
}


void adcPollingTask(void *args)
{
    (void)args;


    Drivers_open();
    Board_driversOpen();

    gAdcQueue =
        xQueueCreateStatic(
            ADC_QUEUE_LENGTH,
            ADC_QUEUE_ITEM_SIZE,
            gAdcQueueStorage,
            &gAdcQueueObj
        );

    configASSERT(gAdcQueue != NULL);

    vQueueAddToRegistry(
        gAdcQueue,
        "ADC Queue"
    );


    gLoggerTask =
        xTaskCreateStatic(
            loggerTask,
            "Logger Task",
            LOGGER_TASK_SIZE,
            NULL,
            LOGGER_TASK_PRI,
            gLoggerTaskStack,
            &gLoggerTaskObj
        );

    configASSERT(gLoggerTask != NULL);

    gSamplerTask =
        xTaskCreateStatic(
            samplerTask,
            "Sampler Task",
            SAMPLER_TASK_SIZE,
            NULL,
            SAMPLER_TASK_PRI,
            gSamplerTaskStack,
            &gSamplerTaskObj
        );

    configASSERT(gSamplerTask != NULL);

    DebugP_log("[ADC Test] Starting ...\r\n");


    ADC_setInterruptSource(
        adcBaseAddr,
        ADC_INT_NUMBER1,
        ADC_SOC_NUMBER0
    );


    ADC_clearInterruptStatus(
        adcBaseAddr,
        ADC_INT_NUMBER1
    );


    DebugP_log(
        "[RTI LED Blink Test] Starting ...\r\n"
    );


    gpioBaseAddr =
        (uint32_t)AddrTranslateP_getLocalAddr(
            GPIO_LED_BASE_ADDR
        );


    pinNum = GPIO_LED_PIN;


    gLedState   = LED_ON;
    gBlinkCount = 0U;
    gAdcRequest = 0U;


    GPIO_setDirMode(
        gpioBaseAddr,
        pinNum,
        GPIO_LED_DIR
    );


    GPIO_pinWriteHigh(
        gpioBaseAddr,
        pinNum
    );


    (void)RTI_counterEnable(
        CONFIG_RTI0_BASE_ADDR,
        RTI_TMR_CNT_BLK_INDEX_0
    );


    DebugP_log(
        "[RTI LED Blink Test] Timer Started ...\r\n"
    );


    vTaskDelete(NULL);
}


void rtiEvent0(void)
{
    if (gLedState == LED_ON)
    {
        GPIO_pinWriteLow(
            gpioBaseAddr,
            pinNum
        );

        gLedState = LED_OFF;
    }
    else
    {
        GPIO_pinWriteHigh(
            gpioBaseAddr,
            pinNum
        );

        gLedState = LED_ON;
    }


    gBlinkCount++;


    gAdcRequest = 1U;
}
