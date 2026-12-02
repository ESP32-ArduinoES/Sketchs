# Como funciona el reproductor MP3

Este proyecto combina cuatro partes principales:

1. **Pantalla tactil y LVGL**: dibuja la interfaz y recibe los pulsos.
2. **Tarjeta SD**: contiene las canciones dentro de la carpeta `/music`.
3. **Biblioteca `Audio`**: abre los archivos MP3, decodifica el audio y controla la reproduccion.
4. **ES8311 por I2S**: envia las muestras digitales a la salida de audio.

## Inicializacion

La ejecucion comienza en [49_ReproductorMP3.ino](49_ReproductorMP3.ino).

### `setup()`

La funcion `setup()` se ejecuta una sola vez al arrancar el ESP32:

1. Inicializa el puerto serie para mostrar mensajes a 115200 baudios.
2. Monta la tarjeta SD con `sdmmc_init(...)`.
3. Inicializa I2S y el codec de audio ES8311.
4. Inicializa el controlador de pantalla.
5. Crea la interfaz de musica con `setup_scr_music(...)`.
6. Carga esa interfaz como pantalla activa con `lv_scr_load(...)`.

La inicializacion importante del audio esta dividida en dos niveles:

- `driver_es8311_init()` configura los pines I2S, I2C y el bus a 44.1 kHz.
- `es8311_codec_init()` configura internamente el chip ES8311.

La inicializacion de la pantalla esta en [display.cpp](display.cpp). LVGL registra dos funciones esenciales:

- `my_disp_flush()` envia a la pantalla las zonas que LVGL quiere dibujar.
- `my_touchpad_read()` consulta el tactil y devuelve el estado y las coordenadas a LVGL.

## Ejecucion continua

Despues de `setup()`, Arduino ejecuta `loop()` continuamente:

```cpp
void loop() {
    screen.routine(); // Actualiza LVGL y procesa tactil
    music_ui_loop();  // Hace avanzar el reproductor y actualiza la barra
    delay(5);         // Repite aproximadamente cada 5 ms
}
```

Por tanto, existen dos ciclos independientes dentro del mismo bucle:

- **LVGL** detecta el tactil y ejecuta las funciones asociadas a los botones.
- **Audio** hace avanzar la reproduccion mediante `audio.loop()`.

## Interfaz de musica

La interfaz se construye en `setup_scr_music()` de [music_ui.cpp](music_ui.cpp).

Se crean:

- Un logo o boton Home.
- Un boton de cancion anterior.
- Un boton de reproduccion o pausa.
- Un boton de detener.
- Un boton de cancion siguiente.
- Un control de volumen.
- Una etiqueta con el nombre de la cancion.
- Una barra de progreso.

Cada boton se conecta a una funcion mediante `lv_obj_add_event_cb(...)`. Estas funciones se llaman automaticamente cuando LVGL recibe pulsaciones del tactil.

## Como se encuentran las canciones

Las canciones se buscan en la carpeta definida por:

```cpp
#define MUSIC_FOLDER "/music"
```

La funcion `music_file_count()` cuenta los archivos visibles dentro de `/music`. Los archivos ocultos y las carpetas se excluyen.

La funcion `music_file_name(index)` devuelve el nombre del archivo correspondiente al indice elegido.

`music_index_num` guarda el indice de la cancion seleccionada. Empieza en `1`, es decir, intenta seleccionar la segunda cancion encontrada.

La lectura de directorios utiliza `list_dir()` definida en [driver_sdmmc.cpp](driver_sdmmc.cpp). Esta funcion abre `/music` y devuelve una lista con el nombre y el tipo de cada entrada.

## Flujo al pulsar Play

Cuando se pulsa el boton de reproduccion:

1. Se invierte `music_button_state`.
2. Se cambia el icono entre pausa y reproduccion.
3. Se comprueba si ya existe una tarea de reproduccion.
4. Si existe, se llama a `audio.pauseResume()` para pausar o continuar.
5. Si no existe, se obtiene el nombre de la cancion desde la SD.
6. Se construye la ruta completa, por ejemplo `/music/cancion.mp3`.
7. `music_load_mp3()` llama a `audio.connecttoFS(SD_MMC, ruta)`.
8. `start_music_task()` activa el servicio de audio.
9. En los siguientes ciclos de `loop()`, `music_ui_loop()` llama a `audio.loop()`.

## Flujo al cambiar de cancion

Al pulsar anterior o siguiente:

1. Se modifica `music_index_num`.
2. Si se sale del primer o ultimo indice, se vuelve al otro extremo.
3. Se detiene la reproduccion actual.
4. Se busca el nuevo nombre de archivo.
5. Se actualiza la etiqueta.
6. Se construye la nueva ruta en la SD.
7. Se carga el MP3.
8. Se inicia la reproduccion nueva.

El comportamiento del indice es ciclico:

- Si se retrocede desde el indice `0`, se pasa al ultimo archivo.
- Si se avanza desde el ultimo archivo, se pasa al indice `0`.

## Volumen

El slider tiene un rango de `0` a `21`. Cuando cambia su valor:

1. LVGL entrega el nuevo valor.
2. Se actualiza el texto `Volume:<valor>`.
3. `music_set_volume(valor)` llama a `audio.setVolume(valor)`.

El nivel de volumen es limitado por la biblioteca `Audio`; no representa directamente una intensidad medida en decibelios.

## Barra de progreso

La barra recibe valores entre `0` y `100`.

En `music_ui_loop()` se realizan estas operaciones:

1. `audio.loop()` procesa otro fragmento de la cancion.
2. Se obtiene la duracion total.
3. Se obtiene la posicion actual.
4. Se calcula el porcentaje con `map(position, 0, duration, 0, 100)`.
5. Se limita el porcentaje a entre `0` y `100` con `constrain(...)`.
6. Se actualiza la barra con `lv_bar_set_value(...)`.

La barra no controla manualmente el salto dentro de la cancion en este sketch: solo se usa para mostrar el progreso.

## Ruta completa del audio

El flujo de datos es el siguiente:

```text
Archivo MP3 en la SD
        |
        v
Audio library lee y decodifica
        |
        v
ESP32/I2S genera MCK, BCK, WS y datos
        |
        v
Codec ES8311 convierte digital a analogico
        |
        v
Altavoz o salida de auriculares
```

Los datos no pasan directamente de la SD al altavoz:

- La SD proporciona los bytes codificados MP3.
- La biblioteca `Audio` los lee y decodifica.
- I2S transporta las muestras digitales al ES8311.
- El ES8311 realiza la conversion digital-analogica.

## Estados de reproduccion

Hay dos variables relacionadas que conviene distinguir:

- `music_task_flag`: indica si el bucle de reproduccion esta activo.
- `music_button_state`: indica el icono o estado esperado del boton Play.

Normalmente deben estar sincronizadas:

- Reproduciendo: ambas valen `1`.
- Pausado: `music_task_flag` puede seguir valiendo `1`, mientras `music_button_state` vale `0`.
- Detenido: ambas valen `0`.

Pulsar Stop llama a `audio.stopSong()` y deja la barra al principio.

## Resumen

La secuencia principal es:

```text
Arduino setup()
  -> montar SD
  -> inicializar I2S y ES8311
  -> inicializar pantalla y tactil
  -> construir interfaz LVGL

Arduino loop()
  -> LVGL procesa la pantalla y el tactil
  -> Audio procesa el MP3
  -> LVGL actualiza nombre y progreso

Pulsar Play
  -> buscar archivo en /music
  -> cargarlo con Audio
  -> procesarlo con audio.loop()
  -> enviarlo por I2S al ES8311
```
