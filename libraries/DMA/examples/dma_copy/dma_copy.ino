/*
  DMA demo: memory-to-memory copy on channel 1, then the same channel
  streaming a string into UART3's data register on the UART TX request.
*/
#include <DMA.h>

static uint8_t src[512];
static uint8_t dst[512];
static uint32_t wsrc[64], wdst[64];

static const char msg[] =
    "this line is pushed out by DMA, not by the CPU, byte by byte\r\n";

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println();
    Serial.println("DMA demo");

    for (uint32_t i = 0; i < sizeof(src); i++) src[i] = (uint8_t)(i * 7u + 1u);
    for (uint32_t i = 0; i < sizeof(dst); i++) dst[i] = 0;
    for (uint32_t i = 0; i < 64; i++) { wsrc[i] = 0xC0DE0000u + i; wdst[i] = 0; }

    DMA.begin();

    /* byte copy */
    uint32_t t0 = micros();
    bool ok = DMA.copy(DMA.CH1, src, dst, sizeof(src), 1);
    uint32_t dt = micros() - t0;
    uint32_t bad = 0;
    for (uint32_t i = 0; i < sizeof(dst); i++) if (dst[i] != src[i]) bad++;
    Serial.print("copy 512 B: ");
    Serial.print(ok ? "ok" : "FAILED");
    Serial.print(", ");
    Serial.print(dt);
    Serial.print(" us, mismatches ");
    Serial.println(bad);

    /* word copy */
    ok = DMA.copy(DMA.CH1, wsrc, wdst, 64, 4);
    bad = 0;
    for (uint32_t i = 0; i < 64; i++) if (wdst[i] != wsrc[i]) bad++;
    Serial.print("copy 64 words: ");
    Serial.print(ok ? "ok" : "FAILED");
    Serial.print(", mismatches ");
    Serial.println(bad);

    /* peripheral request: UART3 TX */
    CW_UART3->CR2_f.DMATX = 1;
    DMA.start(DMA.CH1, msg, (void *)&CW_UART3->TDR, sizeof(msg) - 1, 1, true, false, DMA.UART3_TX);
    while (DMA.busy(DMA.CH1)) { }
    Serial.flush();
    while (CW_UART3->ISR_f.TXBUSY) { }
    Serial.println("uart dma done");
}

void loop() {
    delay(1000);
    Serial.print("half transfers left on ch1: ");
    Serial.println(DMA.remaining(DMA.CH1));
}

