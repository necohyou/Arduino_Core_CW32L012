/*
  sd_read_file — SD card bring-up on the CW32L012.

  Wiring (defaults): CS = PA04, SCK = PA05, MISO = PA06, MOSI = PA07.
  The bus starts at a conservative 125 kHz; call SD.setClockHz(4000000)
  after begin() once the wiring is short and the card is known good.

  What it checks:
    * mounts the FAT16 super-floppy volume and prints its geometry,
    * lists the root directory,
    * reads README.TXT ten times and compares every byte against the first
      copy (file layer, 10/10 expected),
    * reads block 37 ten times (block layer, 10/10 expected).

  A card with an MBR partition table is rejected on purpose; the block
  layer (readBlock / writeBlock) is still usable on such a card.
*/

#include "SD.h"

static const size_t kMax = 256;
static uint8_t firstCopy[kMax];
static uint8_t work[kMax];
static uint8_t blockBuf[512];

void setup()
{
    Serial.begin(115200);
    Serial.println("sd_read_file: start");

    bool ok = SD.begin();
    Serial.print("begin=");
    Serial.print(ok ? 1 : 0);
    Serial.print(" err=");
    Serial.print(SD.lastError());
    Serial.print(" mounted=");
    Serial.print(SD.mounted() ? 1 : 0);
    Serial.print(" sectors=");
    Serial.print((unsigned long)SD.sectorCount());
    Serial.print(" clusters=");
    Serial.print((unsigned long)SD.clusterCount());
    Serial.print(" roots=");
    Serial.println(SD.rootEntries());

    if (!SD.mounted()) {
        Serial.println("no FAT16 super-floppy volume");
        return;
    }

    char names[8][13];
    int n = SD.listRoot(names, 8);
    Serial.print("root entries: ");
    Serial.println(n);
    for (int i = 0; i < n; i++) {
        Serial.print("  ");
        Serial.println(names[i]);
    }

    SdFile f = SD.open("README.TXT");
    if (!f.isOpen()) {
        Serial.println("open README.TXT failed");
        return;
    }
    uint32_t size = f.size();
    size_t got = f.read(firstCopy, kMax);
    f.close();
    Serial.print("README.TXT size=");
    Serial.print((unsigned long)size);
    Serial.print(" first read=");
    Serial.println((int)got);
    Serial.print("head: ");
    for (size_t i = 0; i < 40 && i < got; i++) {
        uint8_t c = firstCopy[i];
        Serial.print((c >= 32 && c < 127) ? (char)c : '.');
    }
    Serial.println();

    /* file layer: ten identical reads */
    int pass = 0;
    for (int round = 0; round < 10; round++) {
        SdFile g = SD.open("README.TXT");
        if (!g.isOpen()) continue;
        size_t m = g.read(work, got);
        g.close();
        bool same = (m == got);
        for (size_t i = 0; same && i < got; i++) {
            if (work[i] != firstCopy[i]) same = false;
        }
        if (same) pass++;
    }
    Serial.print("file read 10 rounds: ");
    Serial.print(pass);
    Serial.println("/10 pass");

    /* block layer: ten reads of the file's first cluster (LBA 37) */
    int bpass = 0;
    for (int round = 0; round < 10; round++) {
        if (SD.readBlock(37, blockBuf) && blockBuf[0] == 'W' && blockBuf[1] == 'H') {
            bpass++;
        }
    }
    Serial.print("block 37 read 10 rounds: ");
    Serial.print(bpass);
    Serial.println("/10 pass");
    Serial.print("last err=");
    Serial.println(SD.lastError());
}

void loop()
{
}
