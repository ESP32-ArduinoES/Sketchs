# Sketch 13.1 - LVGL

Ejemplo basico para ESP32-S3 que inicializa LVGL, configura una pantalla TFT y muestra
centrada la version de LVGL utilizada.

## Archivos

- `Sketch_13.1_LVGL.ino`: punto de entrada Arduino. Ejecuta `setup()` una sola vez y
  mantiene el procesamiento de LVGL desde `loop()`.
- `display.h`: dependencias y declaracion de la clase `Display`.
- `display.cpp`: inicializacion de LVGL, configuracion de la pantalla y funciones de
  transferencia de datos al TFT.

## Funcionamiento

### `setup()`

1. Abre el puerto serie a 115200 baudios.
2. Ejecuta `screen.init()`, que:
   - Inicializa LVGL.
   - Inicializa el controlador TFT correspondiente.
   - Configura la direccion del panel con `TFT_DIRECTION`, cuyo valor actual es `0`.
   - Crea los buffers de dibujo LVGL.
   - Registra el controlador de pantalla.
   - Registra un dispositivo de entrada de tipo puntero.
3. Forma el texto `Hello ESP32-S3! Vx.y.z`, usando la version mayor, menor y de parche
   de LVGL.
4. Crea una etiqueta LVGL sobre la pantalla activa y la centra con `LV_ALIGN_CENTER`.
5. Escribe en el puerto serie `Hello ESP32-S3! Vx.y.z`, `I am LVGL_Arduino` y
   `Setup done`.

### `loop()`

Cada 5 ms llama a `lv_task_handler()`, que permite a LVGL procesar:

- Actualizaciones de widgets.
- Animaciones.
- Eventos y temporizadores.
- La rutina de refresco de la pantalla.

## Paneles compatibles

La seleccion se realiza mediante una macro definida por el proyecto o por el entorno de
compilacion. Solo debe estar activa una macro de panel.

| Macro | Controlador | Resolucion | Implementacion |
|---|---|---:|---|
| `FNK0104N_3P5_320x480_ST77922` | ST77922 | 320 x 480 | Libreria `ST77922.h` |
| `FNK0104AB_2P8_240x320_ILI9341` | ILI9341 | 240 x 320 | Libreria `TFT_eSPI` |
| `FNK0104S_4P0_320x480_ST7796` | ST7796 | 320 x 480 | Libreria `TFT_eSPI` |

Ejemplo para usar el panel ST77922:

```cpp
#define FNK0104N_3P5_320x480_ST77922
```

En Arduino IDE puede definirse en `display.h`, antes de las inclusiones relacionadas con
el panel, o en las opciones de compilacion de su plataforma. En este repositorio el
panel seleccionado debe coincidir tambien con la configuracion de bibliotecas del
entorno.

## Dependencias

Instalar las siguientes bibliotecas y el soporte de placa correspondiente:

- ESP32 Arduino Core para ESP32-S3.
- LVGL.
- `TFT_eSPI` para los paneles ILI9341 y ST7796.
- Libreria `ST77922` para el panel ST77922.

Ademas, LVGL debe tener habilitado `LV_USE_LOG` si se desea ver sus mensajes por el
puerto serie. El codigo registra `my_print()` como salida de log cuando esa opcion esta
habilitada.

## Configuracion de pantalla

La clase `Display` usa estas opciones principales:

- Resolucion del panel detectada mediante las macros.
- Giro TFT configurado por `TFT_DIRECTION`.
- Buffer LVGL de 40 filas:
  - ST77922: `320 x 40` colores.
  - Otros paneles: `screenWidth x 10` colores.
- Funcion `my_disp_flush()` para copiar un area LVGL al controlador TFT.
- Para ST77922, `my_rounder_cb()` ajusta las coordenadas a bloques de 4 pixeles.

## Entrada tactil

El codigo registra un dispositivo LVGL de entrada de tipo puntero, pero
`my_touchpad_read()` no lee actualmente el controlador tactil. Por tanto, el ejemplo no
gestiona entradas tactiles reales:

```cpp
lv_indev_data_t * data
```

En `display.h` se muestran los pines I2C previstos para el modulo ILI9341:

- `I2C_SCL`: 15
- `I2C_SDA`: 16
- `INT_N_PIN`: 17
- `RST_N_PIN`: 18

Estos parametros estan definidos, pero no estan conectados a una lectura tactil dentro
del sketch.

## Compilacion y ejecucion

1. Abrir `Sketch_13.1_LVGL.ino` desde Arduino IDE o un entorno compatible.
2. Seleccionar la placa ESP32-S3 que corresponda al hardware.
3. Seleccionar el panel activo mediante su macro.
4. Instalar LVGL, `TFT_eSPI` y/o la libreria ST77922 segun el panel.
5. Compilar y cargar el sketch.
6. Abrir el Monitor Serie a 115200 baudios.

Al arrancar correctamente, la pantalla mostrara la version de LVGL centrada y el
monitor serie mostrara los mensajes de inicio.
