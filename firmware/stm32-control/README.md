# STM32 Kontrol Kartı

STM32 NUCLEO-F401RE üzerinde çalışan kontrol yazılımı (STM32CubeIDE projesi buraya gelecek).

**Görevler:**
- ESP32-CAM'den gelen paketleri USART1 (DMA) ile alıp CRC kontrolü yapmak
- Pan ve tilt eksenleri için PID döngüleri
- TIM3 ile iki servoyu 50 Hz PWM ile sürmek
- Telemetriyi USART2 üzerinden yer istasyonuna göndermek

**Planlanan FreeRTOS task'ları:** haberleşme, kontrol (PID + PWM), telemetri.
