# UART Paket Protokolü (taslak)

ESP32-CAM → STM32 arasında kullanılacak ikili paket formatı. Ayrıntılar geliştirme sırasında netleşecek.

## Planlanan yapı

| Alan | Açıklama |
|---|---|
| Preamble | Paket başlangıcını bulmak için sabit bayt(lar) |
| Mesaj tipi | Hedef verisi, durum vb. |
| Uzunluk | Veri alanının bayt sayısı |
| Veri | Hedef x, y, güven değeri, kare sayacı |
| CRC | Paket bütünlüğü kontrolü |

## Açık sorular

- CRC türü (CRC-8 mi CRC-16 mı?)
- Koordinatların ölçeği ve veri tipi
- Hedef bulunamadığında ne gönderilecek?
