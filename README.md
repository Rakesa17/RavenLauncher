# RavenLauncher

**RavenLauncher** adalah *firmware launcher* dan *SD Card OTA flasher* ringan buatan saya Rakesa untuk **ESP32**. Proyek ini dirancang agar Anda dapat menyimpan banyak file firmware (`.bin`) di dalam kartu MicroSD, menavigasinya melalui layar OLED 128x64, dan menginstal firmware pilihan langsung ke partisi OTA ESP32 secara mandiri tanpa komputer.

---

## Fitur Utama

* **Auto-Scan Firmware (`.bin`):** Otomatis memindai file `.bin` pada direktori utama (`/`) maupun folder `/bins` di MicroSD (mengabaikan file tersembunyi bawaan sistem).
* **Flash OTA dari MicroSD:** Menginstal file `.bin` langsung ke partisi aplikasi berikutnya (`ota_0` / `ota_1`) lengkap dengan indikator *progress bar* persentase di layar OLED.
* **Quick Boot (`[Boot Installed App]`):** Langsung melakukan *booting* ke aplikasi yang sudah terpasang di partisi `app1` tanpa perlu melakukan proses *flashing* ulang.
* **Rescan MicroSD (`[Rescan SD Card]`):** Memuat ulang pembacaan kartu SD secara *real-time* (menggunakan bus HSPI 1 MHz agar stabil pada rangkaian *perfboard* maupun kabel *jumper*).
* **Rotasi Layar 180° (`[Flip Screen 180]`):** Membalik orientasi layar OLED sesuai posisi pemasangan perangkat dan menyimpannya secara permanen di memori NVS (*Preferences*).
* **Proteksi Bus SPI (`NRF_CSN`):** Menarik pin `CSN` modul nRF24L01 ke kondisi `HIGH` saat *booting* agar tidak terjadi konflik bus SPI.

---

## Konfigurasi Pinout Hardware (ESP32)

### 1. Layar OLED SSD1306 128x64 (I2C)
| Pin OLED | Pin ESP32 | Keterangan |
| :--- | :--- | :--- |
| **SDA** | `GPIO 21` | Jalur data I2C (`OLED_SDA`) |
| **SCL** | `GPIO 22` | Jalur clock I2C (`OLED_SCL`) |
| **VCC** | `3.3V` | Tegangan suplai |
| **GND** | `GND` | Ground |

### 2. Modul MicroSD Card (HSPI)
| Pin MicroSD | Pin ESP32 | Keterangan |
| :--- | :--- | :--- |
| **CS** | `GPIO 15` | Chip Select (`SD_CS`) |
| **SCK** | `GPIO 14` | SPI Clock (`SD_SCK`) |
| **MISO** | `GPIO 17` | Master In Slave Out (`SD_MISO` + *Internal Pull-up*) |
| **MOSI** | `GPIO 13` | Master Out Slave In (`SD_MOSI`) |
| **VCC** | `3.3V` / `5V` | Sesuaikan dengan regulator modul MicroSD |
| **GND** | `GND` | Ground |

### 3. Tombol Navigasi (Active LOW)
Semua tombol menggunakan mode `INPUT_PULLUP` internal ESP32. Hubungkan satu kaki tombol ke pin GPIO di bawah dan kaki lainnya ke **GND**.

| Fungsi Tombol | Pin ESP32 | Kegunaan |
| :--- | :--- | :--- |
| **UP** | `GPIO 27` | Geser pilihan menu ke atas (`BTN_UP`) |
| **DOWN** | `GPIO 26` | Geser pilihan menu ke bawah (`BTN_DOWN`) |
| **OK** | `GPIO 33` | Pilih menu / mulai *install* `.bin` (`BTN_OK`) |
| **BACK** | `GPIO 32` | Kembali cepat ke urutan menu paling atas (`BTN_BACK`) |

### 4. Pin Tambahan / Modul Eksternal
| Komponen | Pin ESP32 | Keterangan |
| :--- | :--- | :--- |
| **nRF24L01 (CSN)** | `GPIO 2` | Diset `OUTPUT HIGH` saat *startup* (`NRF_CSN`) untuk mencegah interferensi SPI |

---

## Cara Penggunaan

1. **Siapkan MicroSD:** Format kartu MicroSD ke **FAT32**, lalu masukkan file firmware berekstensi `.bin` ke direktori utama (`/`) atau ke dalam folder `/bins`.
2. **Partisi ESP32:** Pastikan skema partisi (*Partition Scheme*) ESP32 memiliki minimal dua slot aplikasi OTA (misalnya *Minimal SPIFFS* atau tabel partisi kustom dengan `app0` dan `app1`) sebelum mengunggah kode `RavenLauncher` ini ke slot utama.
3. **Navigasi & Flashing:**
   * Nyalakan ESP32, daftar file `.bin` akan muncul di layar OLED.
   * Gunakan tombol **UP** / **DOWN** untuk memilih firmware, lalu tekan **OK** untuk mulai menginstal.
   * Setelah proses mencapai `100%`, ESP32 akan otomatis *restart* dan menjalankan firmware baru tersebut.
