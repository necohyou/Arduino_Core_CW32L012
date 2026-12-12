/*
  ssd1327_testcard — static test card for the SSD1327 library.

  Top to bottom:
    - 16 vertical bars, one per grey level, black on the left
    - the four reference swatches used by the animation
    - a white ring and a filled mid-grey disc
    - a 2 px frame around the screen

  Use it to check wiring, orientation and how many grey steps the panel really
  resolves before running the animation.

  Wiring: SCK = PA05, MOSI = PA07, CS = PA04, DC = PA02, RST = PA03, VCC = 3V3.
*/

#include <SSD1327.h>

SSD1327 display(PA04, PA02, PA03);

static const Gray4 GRAYS[4] = { Gray4(0), Gray4(5), Gray4(10), Gray4(15) };

static void card(Canvas &fb, int32_t)
{
  fb.clear(Gray4::BLACK);

  /* 16 grey bars, 8 px wide, y = 8..39 */
  for (uint8_t i = 0; i < 16; i++) {
    fb.draw(Rectangle(Point((int16_t)(i * 8), 8), Size(8, 32)),
            PrimitiveStyle::withFill(Gray4(i)));
  }

  /* four reference swatches */
  for (uint8_t i = 0; i < 4; i++) {
    fb.draw(Rectangle(Point((int16_t)(4 + i * 31), 48), Size(28, 14)),
            PrimitiveStyle::withFill(GRAYS[i]));
  }

  /* ring and disc */
  fb.draw(Circle(Point(16, 80), 32), PrimitiveStyle::withStroke(Gray4::WHITE, 2));
  fb.draw(Circle(Point(82, 80), 28), PrimitiveStyle::withFill(Gray4(10)));

  /* frame last so it stays crisp */
  fb.draw(Rectangle(Point(0, 0), Size(128, 128)),
          PrimitiveStyle::withStroke(Gray4::WHITE, 2));
}

void setup()
{
  Serial.begin(115200);
  Serial.println();
  Serial.println("SSD1327 test card");

  display.begin(20000000UL);
  display.setContrast(0x80);
  display.writeFramebuffer(card, 0);
}

void loop()
{
  delay(1000);
}
