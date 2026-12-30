# Monitor de escritorio para impresoras 3D – Informe del proyecto

> **Versión del informe:** 1.0 · **Fecha:** 2026-11-12
> **Estado:** v1.0 funcionando en el hardware (pantalla + MQTT de la Bambu X1C).
> Parche v1.1 propuesto, **sin probar**.

---

## 0. Instrucciones para agentes que retomen el proyecto

- **Idioma:** el usuario habla **español**. Los comentarios del código van en inglés.
- **Herramientas:** **Arduino IDE** (no PlatformIO). El usuario copia y pega archivos completos. Entrega archivos enteros, no fragmentos sueltos, salvo parches pequeños y bien explicados.
- **Nivel:** intermedio-principiante en programación. Explica en qué carpeta va cada archivo y qué ajustes de la placa usar.
- **No reintroducir** el panel/bus de LovyanGFX para controlar la pantalla. Ya falló (ver apartado 7).
- **Reglas de Arduino IDE** que ya han dado problemas:
  1. Un solo `.ino` por carpeta, y la carpeta se llama igual que el `.ino`.
  2. En el `.ino`, nada de `template<>` ni argumentos por defecto. Si hacen falta, van en un `.h`.
- Marca siempre lo que no esté verificado. No inventes códigos de error, puertos ni APIs.

---

## 1. Objetivo

Una pantalla redonda de escritorio que muestra el estado de las impresoras 3D, porque la impresora está debajo de la mesa y su pantalla no se ve. A largo plazo:

- Varias "páginas" que se cambian con un botón: **Bambu Lab X1C**, **Elegoo Saturn 4 Ultra 16K** (resina) y **música del HomePod**.
- **LED RGB** de estado: azul imprimiendo, verde terminado, naranja revisar impresora.
- Carcasa impresa en forma de **bola** para el escritorio.
- **Diseño propio** de la pantalla, hecho por el usuario (no solo con coordenadas en código).

---

## 2. Hardware

| Componente | Detalle |
|---|---|
| Impresora 1 | Bambu Lab X1 Carbon + AMS · IP `TU_IP` · SN `TU_NUMERO_DE_SERIE` |
| Firmware X1C | **Sin actualizar** (hay disponible la 01.12.01.00), por si la actualización restringe el acceso local |
| Impresora 2 | Elegoo Saturn 4 Ultra 16K (resina), **todavía sin integrar** |
| MCU | ESP32-C3 Super Mini (RISC-V, 1 núcleo, 160 MHz, ~320 KB de RAM, 4 MB de flash, sin PSRAM) |
| Pantalla | TFT redonda de 1,28", 240×240, controlador **GC9A01**, SPI, sin táctil, **sin pin BL** (la retroiluminación va siempre encendida) |
| Botón | 1 pulsador entre GPIO0 y GND (pull-up interno) |

### Cableado (verificado y funcionando)

| Señal | GPIO ESP32-C3 |
|---|---|
| SCL (reloj SPI) | 4 |
| SDA (datos SPI, MOSI) | 6 |
| DC | 3 |
| CS | 7 |
| RST | 10 |
| VCC / GND | 3V3 / GND |
| Botón | 0 → GND |

- Se evitan los **GPIO 2, 8 y 9**: son pines de arranque del ESP32-C3.
- **GPIO 20/21** son el puerto serie UART0. El chip envía datos por el GPIO21 al arrancar, así que **no conviene usarlo para un LED**.
- Pines libres probables: **1, 5, 20, 21**. Verificar en el esquema de la placa concreta.

---

## 3. Entorno de desarrollo

| Ajuste | Valor |
|---|---|
| IDE | Arduino IDE 2.x |
| Core | esp32 by Espressif **3.3.11** (esptool 5.3.1) |
| Placa | **ESP32C3 Dev Module** |
| USB CDC On Boot | **Enabled** (si no, el Monitor Serie no muestra nada) |
| Puerto | COM6 (Windows) |
| Monitor Serie | 115200 baudios |
| Partition Scheme | No se ha indicado que haya hecho falta cambiarlo. Si sale *Sketch too big*, usar **Huge APP (3MB No OTA)** |

### Librerías

| Librería | Versión | Uso |
|---|---|---|
| LovyanGFX | ≥ 1.2.0 | **Solo** `LGFX_Sprite`, para dibujar en memoria (fuentes y figuras). No controla la pantalla. |
| PubSubClient (Nick O'Leary) | 2.8 o similar | Cliente MQTT |
| ArduinoJson | 7.x | Lectura de JSON con filtro |

### Estructura de carpetas

```
Documents/Arduino/PrintScreen/
├── test_gc9a01/
│   └── test_gc9a01.ino        # test de pantalla sin librerías (diagnóstico)
└── bambu_display/
    ├── bambu_display.ino      # programa principal
    ├── config.h               # WiFi, impresora, pines y opciones
    └── round_display.h        # driver propio del GC9A01
```

---

## 4. Arquitectura del software (v1.0)

```
MQTT (TLS 8883) ──► PubSubClient ──► ArduinoJson (con filtro) ──► PrinterState (último valor de cada campo)
                                                                        │
Botón GPIO0 ──► pulsación larga ──► comando pause/resume                ▼
                                                     dibujo (LGFX_Sprite 8 bit RGB332, 57,6 KB)
                                                                        │
                                                     RoundDisplay::pushFrame332()
                                                     (tabla RGB332→RGB565, bloques de 20 líneas, SPI a 20 MHz)
                                                                        ▼
                                                                    GC9A01
```

**Decisiones clave:**

- **Driver SPI propio** (`round_display.h`): usa la secuencia de arranque de la librería Adafruit GC9A01A. Ajustes verificados: **MADCTL `0x48`** (orientación y orden BGR) e **inversión ON** (`0x21`). Colores y cuadrantes correctos.
- **Imagen completa en memoria a 8 bits (RGB332)**, en vez de 16 bits. Ocupa 57,6 KB en lugar de 115 KB y deja RAM para TLS y MQTT. Se convierte a RGB565 al enviarla.
- **Se redibuja solo cuando algo cambia** (`dirty`), como mucho cada 200 ms. La imagen se envía entera, así que no parpadea.
- Colores como `uint32_t` en RGB888: LovyanGFX interpreta un `int` simple como RGB565.
- Los mensajes de la impresora son **parciales**: solo se actualizan los campos que vienen en cada mensaje. Si el estado cambia, se escribe en el Monitor Serie.

**Memoria estimada (no medida en este hardware):** imagen 57,6 KB + bloque de conversión 9,6 KB + buffer MQTT 24 KB + TLS (aproximadamente 40-50 KB). El programa escribe `Heap libre` y `bloque max` por el serie al arrancar y al conectar MQTT. **El usuario aún no ha pasado esos valores.**

---

## 5. Protocolo MQTT de la Bambu X1C

- Broker local en la impresora (mosquitto 2.0.10), **puerto 8883 con TLS** y certificado autofirmado (`setInsecure()`).
- Usuario `bblp`. La contraseña es el **Access Code** que aparece en la pantalla de la impresora, en ajustes de red. **No está en este documento.**
- Suscripción: `device/<SN>/report` · Comandos: `device/<SN>/request`.
- Al conectar se envía `{"pushing":{"sequence_id":"N","command":"pushall"}}` para recibir el estado completo, que puede superar los 10 KB.
- El broker admite **pocos clientes a la vez**. Cerrar MQTT Explorer y Bambu Studio si falla con `rc=-2`.
- Comprobado con MQTT Explorer y con el propio ESP32.

**Campos usados (`print.*`):** `gcode_state` (IDLE, PREPARE, RUNNING, PAUSE, FINISH, FAILED), `mc_percent`, `mc_remaining_time` (minutos), `layer_num`, `total_layer_num`, `nozzle_temper`, `bed_temper`, `subtask_name`, `print_error`, `mc_print_error_code` (puede llegar como texto) y `hms` (lista).

**Comandos:** `{"print":{"sequence_id":"N","command":"pause"|"resume","param":""}}`. **Sin probar.** Puede requerir el *Developer Mode* (modo LAN).

---

## 6. Comportamiento actual (v1.0)

| Situación | Anillo (radios 104-118) | Centro |
|---|---|---|
| Sin WiFi o sin MQTT | Gris completo | "SIN CONEXION" + "Buscando WiFi..." o "Conectando MQTT..." |
| Conectado, sin datos | Pista vacía | "ESPERANDO DATOS" |
| RUNNING / PREPARE | Verde, según el % | Trabajo, estado, % grande, tiempo restante, N/B, capa |
| PAUSE | Amarillo, según el % | Igual que arriba, con la etiqueta "PAUSA" |
| FINISH | Azul completo | Trabajo, "TERMINADO", temperaturas |
| FAILED por cancelación | Pista vacía | "CANCELADO" |
| IDLE | Azul completo | "EN REPOSO", temperaturas |
| Alerta | Rojo completo | Triángulo amarillo con "!" + "REVISAR IMPRESORA" |

**Cuándo salta la alerta:** si hay alguna entrada `hms` y `ALERT_ON_HMS = true`, o si `gcode_state` es FAILED, o si `print_error` o `mc_print_error_code` son distintos de 0. Se ignora el código de cancelación `50348044` (`0x0300400C`), que está **sin verificar**.

**Botón GPIO0:** pulsación larga (1 s) = pausa si está en RUNNING, reanuda si está en PAUSE. Muestra un aviso de 2 s.

---

## 7. Historial y lecciones aprendidas

1. **LovyanGFX como driver de pantalla no funcionó:** pantalla negra con `Panel_GC9A01` + `Bus_SPI` en el core 3.3.11. No se averiguó la causa (configuración del bus SPI o DMA en el C3, versión, etc.). El test sin librerías funcionó al momento, así que el cableado y la pantalla están bien.
2. Al principio la retroiluminación **parpadeaba**: inestabilidad de alimentación o contactos. Ahora la placa está estable.
3. **Error `redefinition of 'class LGFX'`:** había dos `.ino` en la misma carpeta y Arduino IDE los une en un solo programa.
4. **Error `variable or field 'readStr' declared void`:** Arduino IDE genera prototipos automáticos y falla con `template<>`. Además, el archivo se llamaba `bambu_display.ino.ino` dentro de una carpeta `bambu_display.ino`.
5. El test se hizo a 4 MHz y el programa va a **20 MHz** sin problemas. 40 MHz está sin probar.

---

## 8. Problemas abiertos

### 8.1 "REVISAR IMPRESORA" aparece al pausar (PRIORIDAD)
- **Hipótesis sin verificar:** al pausar aparecen entradas `hms` (o un código de error) y la lógica las trata como error.
- **Diagnóstico:** pausar y mirar en el Monitor Serie la línea `[PAUSE] ... err=X/Y hms=Z`.
  - `hms` mayor que 0 → la solución es el parche v1.1 (`ALERT_ON_HMS=false`).
  - `err` distinto de `0/0` → añadir ese código a una lista de códigos ignorados, o no alertar en PAUSE.
- **Parche v1.1 (sin probar):** ver el apartado 11.4.

### 8.2 Sin verificar
- El código de cancelación `50348044`.
- Pausa y reanudación por MQTT (¿hace falta el *Developer Mode*?).
- El SPI a 40 MHz.
- El consumo real de memoria (heap).

---

## 9. Hoja de ruta y peticiones del usuario

| # | Funcionalidad | Estado / propuesta |
|---|---|---|
| 1 | Arreglar la alerta en pausa + botón de refresco | Parche v1.1 propuesto |
| 2 | **Layout propio** | Opciones: **A)** tabla de coordenadas en el código · **B)** sprites desde PNG (GIMP/Krita → conversor a array C) · **C) recomendada: LVGL + SquareLine Studio** (editor visual). Una función de envío para LVGL reutilizaría `RoundDisplay`. Falta medir la RAM. **El usuario no ha decidido.** |
| 3 | **Más botones** | Botón 2 (cambiar de página) en **GPIO1**, botón 3 (opcional) en **GPIO20** |
| 4 | **LED de estado** | Un **WS2812** (un solo pin, varios colores) en **GPIO5**. Azul = imprimiendo, verde = terminado, naranja = revisar. Con el LED a 5 V, la señal de 3,3 V suele funcionar pero va justa: alimentarlo a 3,3 V o usar un adaptador de nivel. |
| 5 | **Páginas** | Bambu X1C → Elegoo Saturn 4 Ultra 16K → música. Se cambia con el botón 2. |
| 6 | **Elegoo Saturn 4 Ultra 16K** | **Protocolo sin verificar.** Las Elegoo suelen usar **SDCP** (detección por UDP + WebSocket). Antes de programar: confirmar el protocolo del modelo, su IP y si admite varios clientes. |
| 7 | **Música del HomePod** | El ESP32 no puede leerlo directamente (Apple no tiene API pública). Hace falta un **puente**: Home Assistant (integración Apple TV) o un script con **pyatv** en un PC o Raspberry Pi, que publique por MQTT lo que suena. **Sin verificar** que funcione con el HomePod. |
| 8 | Carcasa en forma de bola | Pendiente, después del hardware definitivo |

### Preguntas pendientes al usuario
1. ¿Qué sale en el Monitor Serie al pausar (`[PAUSE] ...`)?
2. Layout: ¿LVGL + SquareLine o tabla de coordenadas?
3. ¿Tiene Home Assistant, o un PC/Raspberry encendido siempre (para el HomePod)?

---

## 10. Solución de problemas

| Síntoma | Causa / solución |
|---|---|
| El Monitor Serie no muestra nada | Activar *USB CDC On Boot*, revisar el puerto |
| Pantalla negra | Probar `test_gc9a01.ino`. Revisar el cableado pin a pin |
| Imagen con ruido | Bajar `SPI_HZ` a 10 MHz |
| Se queda en "Buscando WiFi..." | `WIFI_LOW_TX_POWER = true` (la antena de la Super Mini es débil; lo cuentan otros usuarios) |
| `rc=4` / `rc=5` | Access Code incorrecto |
| `rc=-2` | IP incorrecta, o demasiados clientes MQTT conectados |
| "ESPERANDO DATOS" para siempre | El `pushall` no cabe: subir `MQTT_BUFFER` a 32 KB |
| `Sketch too big` | Partition Scheme → Huge APP |

---

## 11. Código fuente (v1.0, compila y funciona)

### 11.1 `config.h`

```cpp
// config.h - all user settings in one place
#pragma once
#include <Arduino.h>

// ---------- WiFi ----------
constexpr char WIFI_SSID[] = "TU_WIFI";
constexpr char WIFI_PASS[] = "TU_PASSWORD";
// Some ESP32-C3 Super Mini boards have a weak antenna design and fail to
// connect at full TX power. Set to true if WiFi never connects.
constexpr bool WIFI_LOW_TX_POWER = false;

// ---------- Printer (local MQTT broker) ----------
constexpr char     PRINTER_IP[]  = "TU_IP";
constexpr char     PRINTER_SN[]  = "TU_NUMERO_DE_SERIE";
constexpr char     ACCESS_CODE[] = "XXXXXXXX";      // shown on the printer screen (network settings)
constexpr char     MQTT_USER[]   = "bblp";
constexpr uint16_t MQTT_PORT     = 8883;            // TLS
constexpr uint16_t MQTT_BUFFER   = 24 * 1024;       // full "pushall" report can exceed 10 KB
constexpr uint32_t MQTT_RETRY_MS = 5000;            // wait between reconnect attempts

// ---------- Pins (ESP32-C3 Super Mini) ----------
constexpr int PIN_SCK  = 4;    // display "SCL"
constexpr int PIN_MOSI = 6;    // display "SDA"
constexpr int PIN_DC   = 3;
constexpr int PIN_CS   = 7;
constexpr int PIN_RST  = 10;
constexpr int PIN_BTN  = 0;    // button to GND, internal pull-up

constexpr uint32_t SPI_HZ = 20000000;   // 20 MHz; test passed at 4 MHz, try 40 MHz later

// ---------- Behaviour ----------
constexpr uint32_t LONG_PRESS_MS  = 1000;      // hold time for pause/resume
constexpr uint32_t CODE_CANCELLED = 50348044;  // 0x0300400C = "task canceled" (UNVERIFIED)
constexpr bool     ALERT_ON_HMS   = true;      // any HMS entry triggers the warning screen
```

### 11.2 `round_display.h`

```cpp
// round_display.h - minimal GC9A01 driver without any display library.
// Same init sequence as test_gc9a01.ino, which is proven on this hardware.
#pragma once
#include <Arduino.h>
#include <SPI.h>

// GC9A01 init table. Format: cmd, len, data...
// Bit 0x80 in len = wait 150 ms afterwards. 0x00 as cmd ends the table.
static const uint8_t GC9A01_INIT[] = {
  0xEF, 0, 0xEB, 1, 0x14, 0xFE, 0, 0xEF, 0, 0xEB, 1, 0x14,
  0x84, 1, 0x40, 0x85, 1, 0xFF, 0x86, 1, 0xFF, 0x87, 1, 0xFF,
  0x88, 1, 0x0A, 0x89, 1, 0x21, 0x8A, 1, 0x00, 0x8B, 1, 0x80,
  0x8C, 1, 0x01, 0x8D, 1, 0x01, 0x8E, 1, 0xFF, 0x8F, 1, 0xFF,
  0xB6, 2, 0x00, 0x00,
  0x36, 1, 0x48,                    // MADCTL: orientation + BGR (verified with quadrant test)
  0x3A, 1, 0x05,                    // 16 bit RGB565
  0x90, 4, 0x08, 0x08, 0x08, 0x08,
  0xBD, 1, 0x06, 0xBC, 1, 0x00, 0xFF, 3, 0x60, 0x01, 0x04,
  0xC3, 1, 0x13, 0xC4, 1, 0x13, 0xC9, 1, 0x22, 0xBE, 1, 0x11,
  0xE1, 2, 0x10, 0x0E, 0xDF, 3, 0x21, 0x0C, 0x02,
  0xF0, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,
  0xF1, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,
  0xF2, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,
  0xF3, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,
  0xED, 2, 0x1B, 0x0B, 0xAE, 1, 0x77, 0xCD, 1, 0x63,
  0x70, 9, 0x07, 0x07, 0x04, 0x0E, 0x0F, 0x09, 0x07, 0x08, 0x03,
  0xE8, 1, 0x34,
  0x62, 12, 0x18, 0x0D, 0x71, 0xED, 0x70, 0x70, 0x18, 0x0F, 0x71, 0xEF, 0x70, 0x70,
  0x63, 12, 0x18, 0x11, 0x71, 0xF1, 0x70, 0x70, 0x18, 0x13, 0x71, 0xF3, 0x70, 0x70,
  0x64, 7, 0x28, 0x29, 0xF1, 0x01, 0xF1, 0x00, 0x07,
  0x66, 10, 0x3C, 0x00, 0xCD, 0x67, 0x45, 0x45, 0x10, 0x00, 0x00, 0x00,
  0x67, 10, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x01, 0x54, 0x10, 0x32, 0x98,
  0x74, 7, 0x10, 0x85, 0x80, 0x00, 0x00, 0x4E, 0x00,
  0x98, 2, 0x3E, 0x07,
  0x35, 0,                          // tearing effect on
  0x21, 0,                          // inversion on (verified)
  0x11, 0x80,                       // sleep out + wait
  0x29, 0x80,                       // display on + wait
  0x00
};

class RoundDisplay {
public:
  static constexpr int WIDTH  = 240;
  static constexpr int HEIGHT = 240;

  RoundDisplay(int sck, int mosi, int dc, int cs, int rst, uint32_t hz)
    : sck_(sck), mosi_(mosi), dc_(dc), cs_(cs), rst_(rst),
      spi_(hz, MSBFIRST, SPI_MODE0) {}

  // Configure pins, reset the panel and send the init table
  void begin() {
    buildLut();

    pinMode(cs_, OUTPUT);  digitalWrite(cs_, HIGH);
    pinMode(dc_, OUTPUT);  digitalWrite(dc_, HIGH);
    pinMode(rst_, OUTPUT);
    SPI.begin(sck_, -1, mosi_, -1);   // no MISO, CS handled manually

    // Hardware reset pulse
    digitalWrite(rst_, HIGH); delay(10);
    digitalWrite(rst_, LOW);  delay(20);
    digitalWrite(rst_, HIGH); delay(150);

    // Walk through the init table
    const uint8_t* p = GC9A01_INIT;
    while (*p) {
      const uint8_t cmd = *p++;
      const uint8_t lenByte = *p++;
      const uint8_t len = lenByte & 0x7F;
      sendCmd(cmd, p, len);
      p += len;
      if (lenByte & 0x80) delay(150);
    }
  }

  // Send a full 240x240 frame stored as RGB332 (1 byte per pixel).
  // Each chunk of lines is converted to RGB565 through a lookup table.
  void pushFrame332(const uint8_t* src) {
    setWindow(0, 0, WIDTH - 1, HEIGHT - 1);

    SPI.beginTransaction(spi_);
    digitalWrite(cs_, LOW);
    digitalWrite(dc_, LOW);
    SPI.write(0x2C);                  // memory write
    digitalWrite(dc_, HIGH);

    constexpr int N = WIDTH * CHUNK_LINES;
    for (int y = 0; y < HEIGHT; y += CHUNK_LINES) {
      for (int i = 0; i < N; i++) chunk_[i] = lut_[src[i]];
      SPI.writeBytes(reinterpret_cast<const uint8_t*>(chunk_), N * 2);
      src += N;
    }

    digitalWrite(cs_, HIGH);
    SPI.endTransaction();
  }

private:
  static constexpr int CHUNK_LINES = 20;     // 240 is divisible by 20

  int sck_, mosi_, dc_, cs_, rst_;
  SPISettings spi_;
  uint16_t lut_[256];                        // RGB332 -> RGB565 (byte-swapped)
  uint16_t chunk_[WIDTH * CHUNK_LINES];      // 9.6 KB line buffer

  // Precompute RGB332 -> RGB565. Stored byte-swapped so the bytes in memory
  // are already "high byte first", as the panel expects.
  void buildLut() {
    for (int i = 0; i < 256; i++) {
      const uint16_t r3 = i >> 5, g3 = (i >> 2) & 7, b2 = i & 3;
      const uint16_t r5 = (r3 << 2) | (r3 >> 1);
      const uint16_t g6 = (g3 << 3) | g3;
      const uint16_t b5 = (b2 << 3) | (b2 << 1) | (b2 >> 1);
      const uint16_t c  = (r5 << 11) | (g6 << 5) | b5;
      lut_[i] = (c >> 8) | (c << 8);
    }
  }

  // One command byte (DC low) + optional data bytes (DC high)
  void sendCmd(uint8_t cmd, const uint8_t* data = nullptr, size_t len = 0) {
    SPI.beginTransaction(spi_);
    digitalWrite(cs_, LOW);
    digitalWrite(dc_, LOW);
    SPI.write(cmd);
    if (len) {
      digitalWrite(dc_, HIGH);
      SPI.writeBytes(data, len);
    }
    digitalWrite(cs_, HIGH);
    SPI.endTransaction();
  }

  // Drawing window, inclusive coordinates
  void setWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    const uint8_t col[4] = { uint8_t(x0 >> 8), uint8_t(x0), uint8_t(x1 >> 8), uint8_t(x1) };
    const uint8_t row[4] = { uint8_t(y0 >> 8), uint8_t(y0), uint8_t(y1 >> 8), uint8_t(y1) };
    sendCmd(0x2A, col, 4);
    sendCmd(0x2B, row, 4);
  }
};
```

### 11.3 `bambu_display.ino`

```cpp
// bambu_display.ino
// Desk monitor for a Bambu Lab X1C: ESP32-C3 Super Mini + GC9A01 round TFT.
// Data comes from the printer's local MQTT broker (TLS, port 8883).
// NOTE: no templates and no default arguments here, because the Arduino IDE
// generates function prototypes automatically and those break on both.

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <LovyanGFX.hpp>      // only used for its off-screen sprite (shapes + fonts)

#include "config.h"
#include "round_display.h"

// ============================================================
// Display and colors
// ============================================================
RoundDisplay lcd(PIN_SCK, PIN_MOSI, PIN_DC, PIN_CS, PIN_RST, SPI_HZ);
LGFX_Sprite canvas;           // 240x240 frame buffer, RGB332 (57.6 KB)

constexpr int CX = 120, CY = 120;
constexpr int RING_IN = 104, RING_OUT = 118;

// uint32_t = RGB888 for LovyanGFX (plain int would be read as RGB565)
constexpr uint32_t C_BG     = 0x000000;
constexpr uint32_t C_TEXT   = 0xFFFFFF;
constexpr uint32_t C_DIM    = 0x9090A0;
constexpr uint32_t C_TRACK  = 0x303040;
constexpr uint32_t C_GREEN  = 0x00E040;
constexpr uint32_t C_YELLOW = 0xFFD000;
constexpr uint32_t C_BLUE   = 0x2080FF;
constexpr uint32_t C_RED    = 0xFF2020;
constexpr uint32_t C_GRAY   = 0x606060;

// ============================================================
// Printer state (last known value of every field)
// ============================================================
struct PrinterState {
  char     gcodeState[16] = "";
  char     jobName[64]    = "";
  int      percent        = 0;
  int      remainingMin   = 0;
  int      layer          = 0;
  int      totalLayers    = 0;
  int      nozzle         = 0;   // rounded to whole degrees
  int      bed            = 0;
  uint32_t printError     = 0;
  uint32_t mcErrorCode    = 0;
  int      hmsCount       = 0;
};
PrinterState st;

// ============================================================
// Connection
// ============================================================
WiFiClientSecure net;
PubSubClient     mqtt(net);
JsonDocument     filter;          // keeps only the fields we use
char     topicReport[64];
char     topicRequest[64];
uint32_t seqId       = 0;
uint32_t lastMqttTry = 0;

enum class Link { WIFI, MQTT, OK };
Link lastLink = Link::WIFI;

// ============================================================
// UI flags
// ============================================================
bool     dirty        = true;     // redraw needed
uint32_t lastDraw     = 0;
char     toastMsg[24] = "";
uint32_t toastUntil   = 0;
constexpr uint32_t MIN_FRAME_MS = 200;

// ------------------------------------------------------------
// Small helpers
// ------------------------------------------------------------
bool stateIs(const char* s) { return strcmp(st.gcodeState, s) == 0; }

bool isCancelled() {
  return st.printError == CODE_CANCELLED || st.mcErrorCode == CODE_CANCELLED;
}

// Warning screen: FAILED, error codes or HMS entries (cancel is ignored)
bool hasAlert() {
  if (ALERT_ON_HMS && st.hmsCount > 0) return true;
  if (isCancelled()) return false;
  return stateIs("FAILED") || st.printError != 0 || st.mcErrorCode != 0;
}

void showToast(const char* msg) {
  strlcpy(toastMsg, msg, sizeof(toastMsg));
  toastUntil = millis() + 2000;
  dirty = true;
}

void formatTime(char* out, size_t n, int min) {
  if (min <= 0)      snprintf(out, n, "--");
  else if (min < 60) snprintf(out, n, "%d min", min);
  else               snprintf(out, n, "%dh %02dm", min / 60, min % 60);
}

// ============================================================
// Drawing
// ============================================================

// Centered text, truncated with "..." if wider than maxW (always pass maxW)
void drawText(const char* s, int y, const lgfx::IFont* font, uint32_t color, int maxW) {
  canvas.setFont(font);
  canvas.setTextColor(color);
  canvas.setTextDatum(textdatum_t::middle_center);

  String out = s;
  if (canvas.textWidth(out.c_str()) > maxW) {
    while (out.length() && canvas.textWidth((out + "...").c_str()) > maxW) {
      out.remove(out.length() - 1);
    }
    out += "...";
  }
  canvas.drawString(out.c_str(), CX, y);
}

// Outer ring: dark track + progress arc starting at 12 o'clock, clockwise.
// LovyanGFX angles: 0 deg = 3 o'clock, clockwise -> 270 deg = top.
void drawRing(float frac, uint32_t color) {
  frac = constrain(frac, 0.0f, 1.0f);
  canvas.fillCircle(CX, CY, RING_OUT, frac >= 0.999f ? color : C_TRACK);

  if (frac > 0.0f && frac < 0.999f) {
    const float end = 270.0f + 360.0f * frac;
    if (end <= 360.0f) {
      canvas.fillArc(CX, CY, RING_IN, RING_OUT, 270.0f, end, color);
    } else {                          // split at 0 deg to avoid wrap-around
      canvas.fillArc(CX, CY, RING_IN, RING_OUT, 270.0f, 360.0f, color);
      canvas.fillArc(CX, CY, RING_IN, RING_OUT, 0.0f, end - 360.0f, color);
    }
  }
  canvas.fillCircle(CX, CY, RING_IN - 1, C_BG);   // hollow center
}

void drawTemps(int y) {
  char line[32];
  snprintf(line, sizeof(line), "N %d   B %d", st.nozzle, st.bed);
  drawText(line, y, &fonts::FreeSans9pt7b, C_DIM, 160);
}

void drawOffline() {
  drawRing(1.0f, C_GRAY);
  drawText("SIN CONEXION", 108, &fonts::FreeSansBold12pt7b, C_TEXT, 200);
  drawText(lastLink == Link::WIFI ? "Buscando WiFi..." : "Conectando MQTT...",
           138, &fonts::FreeSans9pt7b, C_DIM, 200);
}

void drawAlert() {
  drawRing(1.0f, C_RED);
  // Yellow warning triangle with exclamation mark
  canvas.fillTriangle(CX, 48, CX - 50, 135, CX + 50, 135, C_YELLOW);
  canvas.fillRoundRect(CX - 5, 72, 10, 38, 4, C_BG);
  canvas.fillCircle(CX, 122, 6, C_BG);
  drawText("REVISAR",   158, &fonts::FreeSansBold12pt7b, C_TEXT, 200);
  drawText("IMPRESORA", 184, &fonts::FreeSansBold12pt7b, C_TEXT, 150);
}

void drawStatus() {
  char line[32];

  // --- Active print: full layout ---
  if (stateIs("RUNNING") || stateIs("PREPARE") || stateIs("PAUSE")) {
    const bool paused = stateIs("PAUSE");
    const uint32_t color = paused ? C_YELLOW : C_GREEN;
    const char* label = paused ? "PAUSA" : stateIs("PREPARE") ? "PREPARANDO" : "IMPRIMIENDO";

    drawRing(st.percent / 100.0f, color);
    drawText(st.jobName, 64, &fonts::FreeSans9pt7b, C_DIM, 150);
    drawText(label, 88, &fonts::FreeSansBold9pt7b, color, 200);

    snprintf(line, sizeof(line), "%d%%", st.percent);
    drawText(line, 122, &fonts::FreeSansBold24pt7b, C_TEXT, 200);

    formatTime(line, sizeof(line), st.remainingMin);
    drawText(line, 156, &fonts::FreeSansBold12pt7b, C_TEXT, 200);

    drawTemps(180);

    snprintf(line, sizeof(line), "Capa %d/%d", st.layer, st.totalLayers);
    drawText(line, 202, &fonts::FreeSans9pt7b, C_DIM, 120);
    return;
  }

  // --- Finished ---
  if (stateIs("FINISH")) {
    drawRing(1.0f, C_BLUE);
    drawText(st.jobName, 80, &fonts::FreeSans9pt7b, C_DIM, 170);
    drawText("TERMINADO", 112, &fonts::FreeSansBold12pt7b, C_BLUE, 200);
    drawTemps(148);
    return;
  }

  // --- Cancelled (FAILED with the cancel code; real errors go to drawAlert) ---
  if (stateIs("FAILED")) {
    drawRing(0.0f, C_BLUE);
    drawText(st.jobName, 80, &fonts::FreeSans9pt7b, C_DIM, 170);
    drawText("CANCELADO", 112, &fonts::FreeSansBold12pt7b, C_TEXT, 200);
    drawTemps(148);
    return;
  }

  // --- Connected, but no report yet ---
  if (st.gcodeState[0] == '\0') {
    drawRing(0.0f, C_BLUE);
    drawText("ESPERANDO DATOS", 120, &fonts::FreeSansBold9pt7b, C_DIM, 200);
    return;
  }

  // --- IDLE or any other state ---
  drawRing(1.0f, C_BLUE);
  drawText("EN REPOSO", 108, &fonts::FreeSansBold12pt7b, C_TEXT, 200);
  drawTemps(140);
}

void drawToast() {
  canvas.fillRoundRect(30, 98, 180, 44, 12, C_TRACK);
  drawText(toastMsg, 120, &fonts::FreeSansBold12pt7b, C_TEXT, 170);
}

// Render the whole frame in RAM, then send it in one go (no flicker)
void drawScreen() {
  canvas.fillScreen(C_BG);
  if (lastLink != Link::OK) drawOffline();
  else if (hasAlert())      drawAlert();
  else                      drawStatus();
  if (toastUntil) drawToast();
  lcd.pushFrame332(static_cast<const uint8_t*>(canvas.getBuffer()));
}

// ============================================================
// MQTT: parsing (plain functions, no templates)
// ============================================================

// Copies a JSON string into a fixed buffer, if the value is a string
void copyStr(char* dst, size_t n, JsonVariantConst v) {
  if (v.is<const char*>()) strlcpy(dst, v.as<const char*>(), n);
}

// Reads an integer or float value, if present
void readInt(int& dst, JsonVariantConst v) {
  if (v.is<float>()) dst = lroundf(v.as<float>());
}

// Error codes may arrive as number or as decimal string
void readCode(uint32_t& dst, JsonVariantConst v) {
  if (v.is<const char*>())   dst = strtoul(v.as<const char*>(), nullptr, 10);
  else if (v.is<uint32_t>()) dst = v.as<uint32_t>();
}

// Reports are partial: only fields present in the message are updated
void applyReport(JsonObjectConst p) {
  copyStr(st.gcodeState, sizeof(st.gcodeState), p["gcode_state"]);
  copyStr(st.jobName,    sizeof(st.jobName),    p["subtask_name"]);
  readInt(st.percent,      p["mc_percent"]);
  readInt(st.remainingMin, p["mc_remaining_time"]);
  readInt(st.layer,        p["layer_num"]);
  readInt(st.totalLayers,  p["total_layer_num"]);
  readInt(st.nozzle,       p["nozzle_temper"]);
  readInt(st.bed,          p["bed_temper"]);
  readCode(st.printError,  p["print_error"]);
  readCode(st.mcErrorCode, p["mc_print_error_code"]);
  if (p["hms"].is<JsonArrayConst>()) st.hmsCount = p["hms"].as<JsonArrayConst>().size();
}

void logState() {
  Serial.printf("[%s] %d%%  capa %d/%d  N%d B%d  err=%lu/%lu  hms=%d  '%s'\n",
                st.gcodeState, st.percent, st.layer, st.totalLayers, st.nozzle, st.bed,
                (unsigned long)st.printError, (unsigned long)st.mcErrorCode,
                st.hmsCount, st.jobName);
}

void onMqttMessage(char* topic, byte* payload, unsigned int len) {
  JsonDocument doc;
  DeserializationError err =
      deserializeJson(doc, payload, len, DeserializationOption::Filter(filter));
  if (err) {
    Serial.printf("JSON error: %s (%u bytes)\n", err.c_str(), len);
    return;
  }

  JsonObjectConst p = doc["print"].as<JsonObjectConst>();
  if (p.isNull()) return;

  const PrinterState before = st;
  applyReport(p);
  // Plain struct: memcmp detects whether anything changed
  if (memcmp(&before, &st, sizeof(st)) != 0) {
    dirty = true;
    logState();
  }
}

// ============================================================
// MQTT: connection and commands
// ============================================================
void requestPushall() {
  char msg[96];
  snprintf(msg, sizeof(msg),
           "{\"pushing\":{\"sequence_id\":\"%lu\",\"command\":\"pushall\"}}",
           (unsigned long)++seqId);
  mqtt.publish(topicRequest, msg);
}

void sendPrintCommand(const char* cmd) {
  char msg[128];
  snprintf(msg, sizeof(msg),
           "{\"print\":{\"sequence_id\":\"%lu\",\"command\":\"%s\",\"param\":\"\"}}",
           (unsigned long)++seqId, cmd);
  const bool ok = mqtt.publish(topicRequest, msg);
  Serial.printf("Comando '%s': %s\n", cmd, ok ? "enviado" : "ERROR al publicar");
}

void connectMqtt() {
  char clientId[32];
  snprintf(clientId, sizeof(clientId), "deskmon-%06lX",
           (unsigned long)(ESP.getEfuseMac() & 0xFFFFFF));

  Serial.printf("MQTT: conectando a %s:%u ...\n", PRINTER_IP, MQTT_PORT);
  if (!mqtt.connect(clientId, MQTT_USER, ACCESS_CODE)) {
    // rc 4/5 = wrong access code, -2 = TCP/TLS failed (IP, LAN, too many clients)
    Serial.printf("MQTT: fallo, rc=%d\n", mqtt.state());
    return;
  }
  mqtt.subscribe(topicReport);
  requestPushall();
  Serial.printf("MQTT: conectado. Heap libre %u, bloque max %u\n",
                ESP.getFreeHeap(), ESP.getMaxAllocHeap());
}

void handleConnection() {
  if (WiFi.status() != WL_CONNECTED) return;      // auto-reconnect handles WiFi
  if (mqtt.connected()) { mqtt.loop(); return; }
  if (lastMqttTry && millis() - lastMqttTry < MQTT_RETRY_MS) return;
  lastMqttTry = millis();
  connectMqtt();
}

// Redraw when WiFi/MQTT status changes
void updateLink() {
  Link now = (WiFi.status() != WL_CONNECTED) ? Link::WIFI
           : (!mqtt.connected())             ? Link::MQTT
           :                                   Link::OK;
  if (now != lastLink) {
    lastLink = now;
    dirty = true;
    Serial.printf("Enlace: %s\n", now == Link::OK ? "OK" : now == Link::MQTT ? "sin MQTT" : "sin WiFi");
  }
}

// ============================================================
// Button: long press = pause / resume
// ============================================================
void onLongPress() {
  if (lastLink != Link::OK)  { showToast("SIN CONEXION");  return; }
  if (stateIs("RUNNING"))    { sendPrintCommand("pause");  showToast("PAUSANDO..."); }
  else if (stateIs("PAUSE")) { sendPrintCommand("resume"); showToast("REANUDANDO..."); }
  else                       { showToast("SIN IMPRESION"); }
}

void handleButton() {
  static bool     down  = false;
  static bool     fired = false;
  static uint32_t since = 0;

  const bool pressed = digitalRead(PIN_BTN) == LOW;
  if (pressed && !down) { down = true; fired = false; since = millis(); }
  else if (!pressed)    { down = false; }

  // A 1 s hold is naturally debounced
  if (down && !fired && millis() - since >= LONG_PRESS_MS) {
    fired = true;
    onLongPress();
  }
}

// ============================================================
// Setup / loop
// ============================================================
void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 2000) delay(10);   // USB CDC: wait briefly
  Serial.println("\n=== bambu_display ===");

  pinMode(PIN_BTN, INPUT_PULLUP);

  // Display first: allocate the frame buffer while RAM is still unfragmented
  lcd.begin();
  canvas.setPsram(false);
  canvas.setColorDepth(8);                        // RGB332
  if (!canvas.createSprite(RoundDisplay::WIDTH, RoundDisplay::HEIGHT)) {
    Serial.println("ERROR: sin memoria para el frame buffer");
    while (true) delay(1000);
  }
  drawScreen();                                   // shows "SIN CONEXION" immediately

  // JSON filter: only these fields of "print" are kept in memory
  const char* fields[] = { "gcode_state", "subtask_name", "mc_percent", "mc_remaining_time",
                           "layer_num", "total_layer_num", "nozzle_temper", "bed_temper",
                           "print_error", "mc_print_error_code", "hms" };
  for (const char* f : fields) filter["print"][f] = true;

  snprintf(topicReport,  sizeof(topicReport),  "device/%s/report",  PRINTER_SN);
  snprintf(topicRequest, sizeof(topicRequest), "device/%s/request", PRINTER_SN);

  net.setInsecure();                              // printer uses a self-signed certificate
  mqtt.setServer(PRINTER_IP, MQTT_PORT);
  mqtt.setCallback(onMqttMessage);
  if (!mqtt.setBufferSize(MQTT_BUFFER)) Serial.println("ERROR: no cabe el buffer MQTT");

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  if (WIFI_LOW_TX_POWER) WiFi.setTxPower(WIFI_POWER_8_5dBm);

  Serial.printf("Heap libre %u, bloque max %u\n", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
}

void loop() {
  handleConnection();
  handleButton();
  updateLink();

  // Toast expired -> redraw without it
  if (toastUntil && millis() > toastUntil) { toastUntil = 0; dirty = true; }

  // Limit frame rate; only redraw when something changed
  if (dirty && millis() - lastDraw >= MIN_FRAME_MS) {
    dirty = false;
    lastDraw = millis();
    drawScreen();
  }
  delay(2);
}
```

### 11.4 Parche v1.1 (propuesto, SIN PROBAR)

**a)** En `config.h`:

```cpp
constexpr bool ALERT_ON_HMS = false;   // HMS entries are warnings, not failures
```

**b)** En `bambu_display.ino`, sustituir `handleButton()` y añadir `onShortPress()` justo encima. Pulsación corta = refrescar (`pushall`); pulsación larga = pausar o reanudar.

```cpp
// Short press = refresh (asks the printer for a full report).
// Long press (1 s) = pause / resume, as before.
void onShortPress() {
  if (lastLink != Link::OK) { showToast("SIN CONEXION"); return; }
  requestPushall();
  showToast("REFRESCANDO...");
}

void handleButton() {
  static bool     down     = false;
  static bool     longDone = false;
  static uint32_t since    = 0;

  const bool pressed = digitalRead(PIN_BTN) == LOW;

  if (pressed && !down) {                       // button just pressed
    down = true;
    longDone = false;
    since = millis();
  }
  if (pressed && down && !longDone && millis() - since >= LONG_PRESS_MS) {
    longDone = true;                            // long press fires while still held
    onLongPress();
  }
  if (!pressed && down) {                       // button released
    down = false;
    if (!longDone) onShortPress();              // released before 1 s = short press
  }
}
```

> Nota: `pushall` refresca los datos, pero si la impresora sigue enviando `hms` o un código de error, la alerta vuelve a salir. Si hace falta poder "descartar" una alerta, habría que añadir que el usuario la marque como vista hasta que cambie el estado.

---

## 12. Fuentes

1. Adafruit GC9A01A Library (secuencia de arranque): https://github.com/adafruit/Adafruit_GC9A01A
2. LovyanGFX: https://github.com/lovyan03/LovyanGFX
3. PubSubClient, API: https://pubsubclient.knolleary.net/api
4. ArduinoJson v7, filtrado de documentos grandes: https://arduinojson.org/v7/how-to/deserialize-a-very-large-document/
5. Arduino CLI, especificación de sketch (unión de `.ino` y prototipos): https://arduino.github.io/arduino-cli/latest/sketch-specification/
6. Arduino-ESP32, API de SPI: https://docs.espressif.com/projects/arduino-esp32/en/latest/api/spi.html
7. OpenBambuAPI, documentación comunitaria del MQTT de Bambu (no oficial): https://github.com/Doridian/OpenBambuAPI
8. LVGL: https://docs.lvgl.io · SquareLine Studio: https://squareline.io
9. Home Assistant, integración Apple TV: https://www.home-assistant.io/integrations/apple_tv/
10. pyatv: https://github.com/postlund/pyatv