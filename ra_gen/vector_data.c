/* generated vector source file - do not edit */
        #include "bsp_api.h"
        /* Do not build these data structures if no interrupts are currently allocated because IAR will have build errors. */
        #if VECTOR_DATA_IRQ_COUNT > 0
        BSP_DONT_REMOVE const fsp_vector_t g_vector_table[BSP_ICU_VECTOR_NUM_ENTRIES] BSP_PLACE_IN_SECTION(BSP_SECTION_APPLICATION_VECTORS) =
        {
                        [0] = sci_uart_rxi_isr, /* SCI7 RXI (Receive data full) */
            [1] = sci_uart_txi_isr, /* SCI7 TXI (Transmit data empty) */
            [2] = sci_uart_tei_isr, /* SCI7 TEI (Transmit end) */
            [3] = sci_uart_eri_isr, /* SCI7 ERI (Receive error) */
            [4] = gpt_counter_overflow_isr, /* GPT0 COUNTER OVERFLOW (Overflow) */
            [5] = sci_uart_rxi_isr, /* SCI9 RXI (Receive data full) */
            [6] = sci_uart_txi_isr, /* SCI9 TXI (Transmit data empty) */
            [7] = sci_uart_tei_isr, /* SCI9 TEI (Transmit end) */
            [8] = sci_uart_eri_isr, /* SCI9 ERI (Receive error) */
            [9] = sci_uart_rxi_isr, /* SCI5 RXI (Receive data full) */
            [10] = sci_uart_txi_isr, /* SCI5 TXI (Transmit data empty) */
            [11] = sci_uart_tei_isr, /* SCI5 TEI (Transmit end) */
            [12] = sci_uart_eri_isr, /* SCI5 ERI (Receive error) */
            [13] = gpt_counter_overflow_isr, /* GPT1 COUNTER OVERFLOW (Overflow) */
            [14] = spi_rxi_isr, /* SPI0 RXI (Receive buffer full) */
            [15] = spi_txi_isr, /* SPI0 TXI (Transmit buffer empty) */
            [16] = spi_tei_isr, /* SPI0 TEI (Transmission complete event) */
            [17] = spi_eri_isr, /* SPI0 ERI (Error) */
        };
        #if BSP_FEATURE_ICU_HAS_IELSR
        const bsp_interrupt_event_t g_interrupt_event_link_select[BSP_ICU_VECTOR_NUM_ENTRIES] =
        {
            [0] = BSP_PRV_VECT_ENUM(EVENT_SCI7_RXI,GROUP0), /* SCI7 RXI (Receive data full) */
            [1] = BSP_PRV_VECT_ENUM(EVENT_SCI7_TXI,GROUP1), /* SCI7 TXI (Transmit data empty) */
            [2] = BSP_PRV_VECT_ENUM(EVENT_SCI7_TEI,GROUP2), /* SCI7 TEI (Transmit end) */
            [3] = BSP_PRV_VECT_ENUM(EVENT_SCI7_ERI,GROUP3), /* SCI7 ERI (Receive error) */
            [4] = BSP_PRV_VECT_ENUM(EVENT_GPT0_COUNTER_OVERFLOW,GROUP4), /* GPT0 COUNTER OVERFLOW (Overflow) */
            [5] = BSP_PRV_VECT_ENUM(EVENT_SCI9_RXI,GROUP5), /* SCI9 RXI (Receive data full) */
            [6] = BSP_PRV_VECT_ENUM(EVENT_SCI9_TXI,GROUP6), /* SCI9 TXI (Transmit data empty) */
            [7] = BSP_PRV_VECT_ENUM(EVENT_SCI9_TEI,GROUP7), /* SCI9 TEI (Transmit end) */
            [8] = BSP_PRV_VECT_ENUM(EVENT_SCI9_ERI,GROUP0), /* SCI9 ERI (Receive error) */
            [9] = BSP_PRV_VECT_ENUM(EVENT_SCI5_RXI,GROUP1), /* SCI5 RXI (Receive data full) */
            [10] = BSP_PRV_VECT_ENUM(EVENT_SCI5_TXI,GROUP2), /* SCI5 TXI (Transmit data empty) */
            [11] = BSP_PRV_VECT_ENUM(EVENT_SCI5_TEI,GROUP3), /* SCI5 TEI (Transmit end) */
            [12] = BSP_PRV_VECT_ENUM(EVENT_SCI5_ERI,GROUP4), /* SCI5 ERI (Receive error) */
            [13] = BSP_PRV_VECT_ENUM(EVENT_GPT1_COUNTER_OVERFLOW,GROUP5), /* GPT1 COUNTER OVERFLOW (Overflow) */
            [14] = BSP_PRV_VECT_ENUM(EVENT_SPI0_RXI,GROUP6), /* SPI0 RXI (Receive buffer full) */
            [15] = BSP_PRV_VECT_ENUM(EVENT_SPI0_TXI,GROUP7), /* SPI0 TXI (Transmit buffer empty) */
            [16] = BSP_PRV_VECT_ENUM(EVENT_SPI0_TEI,GROUP0), /* SPI0 TEI (Transmission complete event) */
            [17] = BSP_PRV_VECT_ENUM(EVENT_SPI0_ERI,GROUP1), /* SPI0 ERI (Error) */
        };
        #endif
        #endif