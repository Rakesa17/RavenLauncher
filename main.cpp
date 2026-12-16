#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <Update.h>
#include <Preferences.h>
#include <U8g2lib.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <vector>

// ================= KONFIGURASI PIN HARDWARE =================
// OLED I2C (SDA=21, SCL=22)
#define OLED_SDA 21
#define OLED_SCL 22

// 4 Tombol Navigasi (Active LOW)
#define BTN_UP   27
#define BTN_DOWN 26
#define BTN_OK   33
#define BTN_BACK 32

// MicroSD SPI (HSPI)
#define SD_CS    15
#define SD_SCK   14
#define SD_MISO  17
#define SD_MOSI  13

// Pin CSN nRF24L01 (ditarik HIGH agar VSPI tidak mengganggu)
#define NRF_CSN  2
// ============================================================

U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
SPIClass sdSPI(HSPI);
Preferences prefs;

struct MenuItem {
    String label;
    String path;
    bool isAction;
    int actionId; // 1 = Boot App1, 2 = Rescan SD, 3 = Flip Screen
};

std::vector<MenuItem> menuItems;
int selectedIdx = 0;
int scrollOffset = 0;
bool sdReady = false;
bool screenFlipped = false;

// ---------------- FUNGSI TAMPILAN OLED ----------------
void applyRotation() {
    u8g2.setDisplayRotation(screenFlipped ? U8G2_R2 : U8G2_R0);
}

void showStatus(const char* title, const char* line1, const char* line2 = "") {
    u8g2.clearBuffer();
    u8g2.drawFrame(0, 0, 128, 64);
    u8g2.drawBox(0, 0, 128, 14);
    u8g2.setDrawColor(0);
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(4, 11, title);
    u8g2.setDrawColor(1);

    u8g2.drawStr(6, 32, line1);
    u8g2.drawStr(6, 46, line2);
    u8g2.sendBuffer();
}

void drawProgress(const char* filename, uint8_t percent) {
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(2, 12, "INSTALLING FIRMWARE");

    String shortName = filename;
    if (shortName.length() > 20) shortName = shortName.substring(0, 20);
    u8g2.drawStr(2, 26, shortName.c_str());

    // Bingkai Progress Bar
    u8g2.drawFrame(4, 34, 120, 14);
    int barWidth = (116 * percent) / 100;
    u8g2.drawBox(6, 36, barWidth, 10);

    char pctStr[16];
    snprintf(pctStr, sizeof(pctStr), "%d%%", percent);
    u8g2.drawStr(54, 60, pctStr);
    u8g2.sendBuffer();
}

void drawMenu() {
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_6x10_tf);

    // Header Bar
    u8g2.drawBox(0, 0, 128, 13);
    u8g2.setDrawColor(0);
    u8g2.drawStr(3, 10, "RAVEN LAUNCHER");
    u8g2.drawStr(88, 10, sdReady ? "[SD:OK]" : "[NO SD]");
    u8g2.setDrawColor(1);

    // Daftar Menu (Maksimal 4 baris tampil sekaligus)
    const int maxVisible = 4;
    if (selectedIdx < scrollOffset) scrollOffset = selectedIdx;
    if (selectedIdx >= scrollOffset + maxVisible) scrollOffset = selectedIdx - maxVisible + 1;

    for (int i = 0; i < maxVisible; i++) {
        int itemIdx = scrollOffset + i;
        if (itemIdx >= (int)menuItems.size()) break;

        int yPos = 15 + (i * 12);
        String text = menuItems[itemIdx].label;
        if (text.length() > 20) text = text.substring(0, 20);

        if (itemIdx == selectedIdx) {
            u8g2.drawBox(1, yPos, 126, 11);
            u8g2.setDrawColor(0);
            u8g2.drawStr(4, yPos + 9, text.c_str());
            u8g2.setDrawColor(1);
        } else {
            u8g2.drawStr(4, yPos + 9, text.c_str());
        }
    }
    u8g2.sendBuffer();
}

// ---------------- FUNGSI SD CARD & SCAN .BIN ----------------
void scanBinFolder(const char* dirPath) {
    File dir = SD.open(dirPath);
    if (!dir || !dir.isDirectory()) return;

    File entry;
    while ((entry = dir.openNextFile())) {
        if (!entry.isDirectory()) {
            String name = String(entry.name());
            String lower = name;
            lower.toLowerCase();

            // Abaikan file hidden macOS/Windows & hanya ambil .bin
            if (!name.startsWith(".") && lower.endsWith(".bin")) {
                String fullPath = String(dirPath);
                if (!fullPath.endsWith("/")) fullPath += "/";
                // Pastikan path bersih tanpa dobel nama folder
                int lastSlash = name.lastIndexOf('/');
                String cleanName = (lastSlash >= 0) ? name.substring(lastSlash + 1) : name;
                fullPath += cleanName;

                menuItems.push_back({cleanName, fullPath, false, 0});
            }
        }
        entry.close();
    }
    dir.close();
}

void refreshMenu() {
    menuItems.clear();
    selectedIdx = 0;
    scrollOffset = 0;

    SD.end();
    sdSPI.end();
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);
    pinMode(SD_MISO, INPUT_PULLUP);
    sdSPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
    delay(25);

    // Clock aman 1 MHz untuk kabel perfboard
    if (SD.begin(SD_CS, sdSPI, 1000000)) {
        sdReady = true;
        scanBinFolder("/");
        scanBinFolder("/bins");
    } else {
        sdReady = false;
    }

    // Menu Bawaan Sistem
    menuItems.push_back({"[Boot Installed App]", "", true, 1});
    menuItems.push_back({"[Rescan SD Card]",     "", true, 2});
    menuItems.push_back({"[Flip Screen 180]",    "", true, 3});
}

// ---------------- FUNGSI BOOT & FLASH OTA ----------------
void bootTargetApp() {
    const esp_partition_t* app1 = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, NULL
    );
    if (!app1) {
        showStatus("BOOT ERROR", "Partisi app1", "tidak ditemukan!");
        delay(1500);
        return;
    }

    esp_err_t err = esp_ota_set_boot_partition(app1);
    if (err != ESP_OK) {
        showStatus("BOOT ERROR", "Slot app1 kosong!", "Install .bin dulu");
        delay(1500);
        return;
    }

    showStatus("BOOTING", "Menjalankan app...", "");
    delay(500);
    ESP.restart();
}

void installBinFromSD(const String& path, const String& label) {
    File binFile = SD.open(path, FILE_READ);
    if (!binFile) {
        showStatus("SD ERROR", "Gagal buka file", label.c_str());
        delay(1500);
        return;
    }

    size_t fileSize = binFile.size();
    const esp_partition_t* target = esp_ota_get_next_update_partition(NULL);

    if (!target || fileSize == 0 || fileSize > target->size) {
        binFile.close();
        showStatus("SIZE ERROR", "File terlalu besar", "atau kosong!");
        delay(1800);
        return;
    }

    if (!Update.begin(fileSize, U_FLASH)) {
        binFile.close();
        showStatus("FLASH ERROR", "Update.begin gagal", "");
        delay(1500);
        return;
    }

    uint8_t buf[4096];
    size_t written = 0;
    uint8_t lastPct = 255;

    while (binFile.available()) {
        size_t len = binFile.read(buf, sizeof(buf));
        if (len == 0) break;

        if (Update.write(buf, len) != len) {
            binFile.close();
            Update.abort();
            showStatus("WRITE ERROR", "Gagal tulis flash!", "");
            delay(1500);
            return;
        }

        written += len;
        uint8_t pct = (written * 100) / fileSize;
        if (pct != lastPct && (pct % 5 == 0 || pct == 100)) {
            drawProgress(label.c_str(), pct);
            lastPct = pct;
        }
    }
    binFile.close();

    if (Update.end(true)) {
        showStatus("SUKSES!", "Install selesai.", "Restarting...");
        delay(800);
        ESP.restart();
    } else {
        showStatus("VERIFY ERROR", "Firmware korup!", "");
        delay(1500);
    }
}

// ---------------- SETUP & LOOP ----------------
void setup() {
    Serial.begin(115200);

    // Amankan pin CSN nRF24L01
    pinMode(NRF_CSN, OUTPUT);
    digitalWrite(NRF_CSN, HIGH);

    // Setup 4 Tombol
    pinMode(BTN_UP, INPUT_PULLUP);
    pinMode(BTN_DOWN, INPUT_PULLUP);
    pinMode(BTN_OK, INPUT_PULLUP);
    pinMode(BTN_BACK, INPUT_PULLUP);

    // Baca setting rotasi layar dari NVS
    prefs.begin("launcher", false);
    screenFlipped = prefs.getBool("flip", false);

    // Inisialisasi OLED I2C
    Wire.begin(OLED_SDA, OLED_SCL);
    u8g2.begin();
    applyRotation();

    showStatus("RAVEN LAUNCHER", "Memuat MicroSD...", "");
    refreshMenu();
    drawMenu();
}

void loop() {
    if (digitalRead(BTN_UP) == LOW) {
        if (!menuItems.empty()) {
            selectedIdx = (selectedIdx - 1 + menuItems.size()) % menuItems.size();
            drawMenu();
        }
        delay(180);
    }

    if (digitalRead(BTN_DOWN) == LOW) {
        if (!menuItems.empty()) {
            selectedIdx = (selectedIdx + 1) % menuItems.size();
            drawMenu();
        }
        delay(180);
    }

    if (digitalRead(BTN_OK) == LOW) {
        delay(180);
        if (!menuItems.empty()) {
            MenuItem item = menuItems[selectedIdx];
            if (item.isAction) {
                if (item.actionId == 1) {
                    bootTargetApp();
                } else if (item.actionId == 2) {
                    showStatus("SCANNING", "Membaca ulang SD...", "");
                    refreshMenu();
                    drawMenu();
                } else if (item.actionId == 3) {
                    screenFlipped = !screenFlipped;
                    prefs.putBool("flip", screenFlipped);
                    applyRotation();
                    drawMenu();
                }
            } else {
                installBinFromSD(item.path, item.label);
                drawMenu();
            }
        }
    }

    if (digitalRead(BTN_BACK) == LOW) {
        selectedIdx = 0;
        scrollOffset = 0;
        drawMenu();
        delay(180);
    }
}