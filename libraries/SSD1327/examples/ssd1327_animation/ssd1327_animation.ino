/*
  ssd1327_animation — 16-level greyscale demo, ported from the RP2040/embassy
  Rust sketch (ssd1327-animation).

  The drawing code below is a line-by-line translation of the Rust loop: same
  colours, same geometry, same triangle waves, same 30 fps pacing.  Only the
  framebuffer differs — the Rust version kept a flat 8 KiB Gray4 buffer, this
  one lets the driver run `scene()` once per 32-row band because 8 KiB does
  not fit in 8 KiB of RAM.

  Wiring: SCK = PA05, MOSI = PA07, CS = PA04, DC = PA02, RST = PA03, VCC = 3V3.
  Compile with SPI1 enabled:  clock=147m, spi1=on
*/

#include <SSD1327.h>

#define PIN_CS   PA04
#define PIN_DC   PA02
#define PIN_RST  PA03

SSD1327 display(PIN_CS, PIN_DC, PIN_RST);

/* the four levels the Rust sketch used: black / dark / light / white */
static const Gray4 GRAYS[4] = { Gray4(0), Gray4(5), Gray4(10), Gray4(15) };

/* 0..max, bouncing back and forth, period in frames */
static int32_t triangleWave(int32_t t, int32_t period, int32_t max)
{
  int32_t phase = t % period;
  if (phase < 0) phase += period;
  if (phase < period / 2) return phase * 2 * max / period;
  return (period - phase) * 2 * max / period;
}

static void scene(Canvas &fb, int32_t frame)
{
  /* background changes one grey step every 3 s (90 frames at 30 fps) */
  fb.clear(GRAYS[(frame / 90) & 3]);

  /* four reference swatches along the top */
  for (uint8_t i = 0; i < 4; i++) {
    fb.draw(Rectangle(Point((int16_t)(4 + i * 31), 4), Size(28, 14)),
            PrimitiveStyle::withFill(GRAYS[i]));
  }

  /* white frame */
  fb.draw(Rectangle(Point(2, 2), Size(124, 124)),
          PrimitiveStyle::withStroke(Gray4::WHITE, 2));

  /* bouncing ball: white ring, dark core, concentric */
  const int16_t ballX = (int16_t)(16 + triangleWave(frame, 120, 88));
  const int16_t ballY = (int16_t)(38 + triangleWave(frame + 30, 90, 42));
  fb.draw(Circle(Point(ballX, ballY), 22), PrimitiveStyle::withFill(Gray4::WHITE));
  fb.draw(Circle(Point((int16_t)(ballX + 5), (int16_t)(ballY + 5)), 12),
          PrimitiveStyle::withFill(GRAYS[1]));

  /* pulsing frame, mid grey */
  const int16_t pad = (int16_t)triangleWave(frame, 160, 16);
  fb.draw(Rectangle(Point((int16_t)(14 + pad), (int16_t)(26 + pad)),
                    Size((int16_t)(100 - 2 * pad), (int16_t)(76 - 2 * pad))),
          PrimitiveStyle::withStroke(GRAYS[2], 2));

  /* triangle sliding left and right, dark grey */
  const int16_t triX = (int16_t)(30 + triangleWave(frame + 20, 140, 60));
  fb.draw(Triangle(Point(triX, 70), Point((int16_t)(triX + 28), 100),
                   Point((int16_t)(triX - 28), 100)),
          PrimitiveStyle::withFill(GRAYS[1]));

  /* four scan lines along the bottom, one per grey level */
  for (uint8_t i = 0; i < 4; i++) {
    const int16_t y = (int16_t)(106 + i * 5);
    const int16_t x = (int16_t)(8 + triangleWave(frame + i * 15, 100, 70));
    fb.draw(Line(Point(x, y), Point((int16_t)(x + 40), y)),
            PrimitiveStyle::withStroke(GRAYS[i], 2));
  }
}

void setup()
{
  Serial.begin(115200);
  Serial.println();
  Serial.println("SSD1327 128x128 16-level greyscale animation");

  display.begin(20000000UL);       /* SCK request; 18.375 MHz at PCLK 73.5 MHz */
  display.setContrast(0x80);
  display.clear(Gray4::BLACK);
}

void loop()
{
  static int32_t  frame = 0;
  static uint32_t lastReport = 0;
  static uint32_t framesThisWindow = 0;
  static uint32_t drawUsSum = 0;

  uint32_t t0 = micros();
  display.writeFramebuffer(scene, frame);
  uint32_t drawUs = micros() - t0;

  frame++;
  framesThisWindow++;
  drawUsSum += drawUs;

  uint32_t spent = micros() - t0;
  if (spent < 33333UL) {           /* hold ~30 fps, like the Rust delay */
    delayMicroseconds(33333UL - spent);
  }

  if (millis() - lastReport >= 1000) {
    Serial.print("fps ");
    Serial.print(framesThisWindow);
    Serial.print("  draw ");
    Serial.print(drawUsSum / framesThisWindow / 1000UL);
    Serial.println(" ms/frame");
    framesThisWindow = 0;
    drawUsSum = 0;
    lastReport = millis();
  }
}
