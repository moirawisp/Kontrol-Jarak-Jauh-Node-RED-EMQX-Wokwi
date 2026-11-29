# Sistem Kontrol Jarak Jauh dengan Node-RED, EMQX, dan Wokwi

Challenge Pemrograman Internet of Things (SIF1502)

Proyek ini membangun dashboard Node-RED untuk memantau suhu dan mengontrol perangkat ESP32 yang disimulasikan di Wokwi. Komunikasi dua arah berjalan lewat broker publik `broker.emqx.io:1883`. Semua topik memakai awalan `iot/2410020174/` agar tidak bentrok dengan pengguna lain.

Level yang dikerjakan: **Level 1, Level 2, dan Level 3**.

## 1. Arsitektur Sistem

```mermaid
flowchart LR
    subgraph W["Wokwi (ESP32 simulasi)"]
        DHT["DHT22 (GPIO 15)"] --> ESP["ESP32"]
        ESP --> LED["LED (GPIO 2)"]
        ESP --> BUZ["Buzzer (GPIO 4)"]
        ESP --> SRV["Servo (GPIO 13)"]
    end
    ESP <-->|"MQTT 1883"| EMQX[("broker.emqx.io")]
    EMQX <-->|"MQTT 1883"| NR["Node-RED + Dashboard"]
    NR --> USER["Browser: localhost:1880/ui"]
```

- **Uplink (monitoring):** ESP32 membaca DHT22 lalu mempublikasikan suhu tiap 5 detik. Node-RED berlangganan topik suhu dan menampilkannya di gauge.
- **Downlink (kontrol):** switch dan slider di dashboard mempublikasikan perintah. ESP32 berlangganan topik kontrol lalu menggerakkan aktuator.
- **Feedback status:** setelah menjalankan perintah, ESP32 mempublikasikan status aktuator sehingga dashboard menampilkan keadaan yang sebenarnya.

## 2. Daftar Topik MQTT

| Fungsi | Topik | Arah | Payload | Level |
|---|---|---|---|---|
| Suhu | `iot/2410020174/sensor/suhu` | ESP32 ke Node-RED | angka, contoh `24.0` | 1 |
| Kontrol LED | `iot/2410020174/aktuator/led` | Node-RED ke ESP32 | `ON` atau `OFF` | 1 |
| Status LED | `iot/2410020174/status/led` | ESP32 ke Node-RED | `ON` atau `OFF` | 1 |
| PWM LED | `iot/2410020174/aktuator/pwm` | Node-RED ke ESP32 | angka 0 sampai 255 | 2 |
| Status PWM | `iot/2410020174/status/pwm` | ESP32 ke Node-RED | angka 0 sampai 255 | 2 |
| Alarm suhu | `iot/2410020174/alarm/suhu` | ESP32 ke Node-RED | `ALARM: 38.4 C` atau `NORMAL` | 2 |
| Mode | `iot/2410020174/mode` | Node-RED ke ESP32 | `AUTO` atau `MANUAL` | 3 |
| Status mode | `iot/2410020174/status/mode` | ESP32 ke Node-RED | `AUTO` atau `MANUAL` | 3 |
| Kontrol buzzer | `iot/2410020174/aktuator/buzzer` | Node-RED ke ESP32 | `ON` atau `OFF` | 3 |
| Status buzzer | `iot/2410020174/status/buzzer` | ESP32 ke Node-RED | `ON` atau `OFF` | 3 |
| Kontrol servo | `iot/2410020174/aktuator/servo` | Node-RED ke ESP32 | angka 0 sampai 180 | 3 |
| Status servo | `iot/2410020174/status/servo` | ESP32 ke Node-RED | angka 0 sampai 180 | 3 |

## 3. Hasil Per Level

### Level 1 (Dasar)

Kriteria yang dipenuhi:
- ESP32 membaca DHT22 dan mempublikasikan suhu tiap 5 detik.
- Node-RED menampilkan suhu pada `ui_gauge` dengan rentang 0 sampai 50 derajat Celsius.
- `ui_switch` mengirim `ON` atau `OFF` untuk mengontrol LED di GPIO 2.
- ESP32 mempublikasikan status LED dan Node-RED menampilkannya pada `ui_text`.

Link proyek Wokwi: **https://wokwi.com/projects/481992455703539713**

Screenshot Serial Monitor: 

`<img width="1352" height="641" alt="wokwi Lv 1" src="https://github.com/user-attachments/assets/f98bb915-72f6-49b8-86ab-06b4f1af6916" />
`

Screenshot dashboard: 

`<img width="664" height="313" alt="dashboard lv 1" src="https://github.com/user-attachments/assets/ffd9c481-f6b4-4632-9987-d76554a39101" />
`

### Level 2 (Menengah)

Tambahan dari Level 1:
- `ui_slider` (0 sampai 255) mengatur kecerahan LED di GPIO 2 melalui PWM.
- Node-RED menampilkan notifikasi merah saat suhu lebih dari 35 derajat Celsius (teks alarm dan `ui_toast`).
- ESP32 mengirim alarm ke `iot/2410020174/alarm/suhu` ketika suhu lebih dari 35 derajat Celsius, dan mengirim `NORMAL` saat suhu kembali aman.

Link proyek Wokwi: **https://wokwi.com/projects/481993428695150593**

Screenshot Serial Monitor: 

`<img width="1352" height="641" alt="wokwi lv 2" src="https://github.com/user-attachments/assets/ba3702f2-c442-431f-af9f-f66ca6cda6ca" />
`

Screenshot dashboard: 

`<img width="828" height="424" alt="dashboard lv 2" src="https://github.com/user-attachments/assets/2c5ba2a6-a131-49a6-80d5-3b661a43e4cb" />
`

### Level 3 (Lanjutan)

Tambahan dari Level 2:
- Buzzer di GPIO 4 dan servo di GPIO 13.
- Node-RED memiliki switch mode AUTO/MANUAL, switch buzzer, dan slider servo (0 sampai 180 derajat).
- **Mode AUTO:** suhu lebih dari 35 derajat Celsius membuat buzzer menyala dan servo berputar ke 90 derajat. Suhu 35 derajat Celsius atau kurang mematikan buzzer dan mengembalikan servo ke 0 derajat.
- **Mode MANUAL:** buzzer dan servo dikontrol penuh dari dashboard. Saat mode AUTO aktif, perintah manual untuk buzzer dan servo ditolak oleh ESP32 dan status asli dikirim kembali.
- Dashboard menampilkan status mode dan status semua aktuator.

Link proyek Wokwi: **https://wokwi.com/projects/481994473641082881**

Screenshot Serial Monitor: 

`<img width="1349" height="639" alt="wokwi lv 3" src="https://github.com/user-attachments/assets/7d6ec2e8-93e6-4705-ae53-2a4068241a96" />
`

Screenshot dashboard: 

`<img width="1030" height="439" alt="dashboard lv 3" src="https://github.com/user-attachments/assets/45357f0d-4a68-4f0e-ab8d-37590a852cac" />
`

## 4. Kendala dan Solusi

| Kendala | Solusi |
|---|---|
| Kompilasi pertama di Wokwi memakan waktu karena antrean akun gratis dan pengunduhan library | Menunggu proses selesai. Setelah library tersimpan, kompilasi berikutnya lebih cepat |
| Pada awal pengujian, status LED di dashboard belum berubah setelah switch diklik | Memastikan simulasi sudah berjalan stabil dan jendela Wokwi terlihat berdampingan dengan dashboard. Setelah itu feedback muncul dan status sinkron |
| Broker EMQX bersifat publik sehingga Client ID dan topik berpotensi bentrok dengan pengguna lain | Client ID dibuat unik dari NIM dan angka acak, dan semua topik memakai awalan `iot/NIM/` |
| LED, buzzer, dan servo sama-sama memakai PWM sehingga berpotensi berebut timer dan channel | Semua keluaran PWM dikelola lewat library ESP32Servo dengan alokasi timer di awal program |
| Perintah manual bisa bertabrakan dengan aturan otomatis pada mode AUTO | ESP32 menolak perintah manual buzzer dan servo saat AUTO, lalu mengirim status asli agar dashboard tidak menampilkan keadaan palsu |

## 5. Isi Repositori

```
level1/   sketch.ino, diagram.json, libraries.txt, flow-level1.json
level2/   sketch.ino, diagram.json, libraries.txt, flow-level2.json
level3/   sketch.ino, diagram.json, libraries.txt, flow-level3.json
screenshot/   bukti dashboard dan Serial Monitor tiap level
video/demo.mp4   video demo (maksimal 2 menit)
README.md   laporan ini
```

## 6. Cara Menjalankan

1. Buka link proyek Wokwi sesuai level, lalu klik **Start**. Serial Monitor menampilkan koneksi ke `broker.emqx.io`.
2. Jalankan Node-RED dengan perintah `node-red`, lalu import file `flow-levelX.json` dan klik **Deploy**.
3. Buka `http://localhost:1880/ui` dan pilih tab dashboard sesuai level.
4. Uji kontrol dari dashboard dan amati reaksi di Wokwi.

## 7. Video Demo

File video ada di `challege-demo.mp4`.
