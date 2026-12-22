
#include <lvgl.h>                                     // Biblioteca gráfica.
#include "FT6336U.h"                                  // Biblioteca panel táctil.
#include <TFT_eSPI.h>                                 // Bibliotea pantalla.
#include "Wire.h"                                     // Biblioteca I2C
#include "SD_MMC.h"                                   // Biblioteca tarjeta SD
#include "Audio.h"                                    // Biblioteca para MP3 y WAV                         
#include "ESP_I2S.h"                                  // Biblioteca I2S
#include "es8311.h"                                   // Biblioteca Audio Codec 
#include "music_controls.h"                           // Imágenes de control (play/pause)
#include "sd_card.h"                                  // Lectura de tarjeta SD
#include "folder_access.h"                            // Lectura de carpetas y archivos
#include <vector>                                     // Manejo de arrays
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>


constexpr uint8_t I2C_SCL = 15;                       // Pines I2C panel táctil FT6336U
constexpr uint8_t I2C_SDA = 16;
constexpr uint8_t INT_N_PIN = 17;
constexpr uint8_t RST_N_PIN = 18;

constexpr uint8_t SD_SCK_PIN = 38;                    // Pines tarjeta SD
constexpr uint8_t SD_CMD_PIN = 40;
constexpr uint8_t SD_D0_PIN = 39;
constexpr uint8_t SD_D1_PIN = 41;
constexpr uint8_t SD_D2_PIN = 48;
constexpr uint8_t SD_D3_PIN = 47;

constexpr uint8_t I2S_MCK_PIN = 4;                    // Pines Codec de Audio
constexpr uint8_t I2S_BCK_PIN = 5;
constexpr uint8_t I2S_DINT_PIN = 6;
constexpr uint8_t I2S_DOUT_PIN = 8;
constexpr uint8_t I2S_WS_PIN = 7;
constexpr uint8_t AP_ENABLE_PIN = 1;                  // Activar amplificador

static Audio audio;
static I2SClass es8311_i2s;
static bool audio_started = false;

enum class AudioCommandType : uint8_t {
    StartTrack,
    PauseResume,
    SetVolume,
    SetLoop
};

struct AudioCommand {
    AudioCommandType type;
    size_t track;
    int value;
};

struct AudioStatus {
    uint32_t duration;
    uint32_t position;
};

static QueueHandle_t audio_command_queue = nullptr;
static QueueHandle_t audio_status_queue = nullptr;

static void send_audio_command(AudioCommandType type, size_t track = 0, int value = 0)
{
    if (audio_command_queue == nullptr) {
        return;
    }

    const AudioCommand command{type, track, value};
    xQueueSend(audio_command_queue, &command, 0);
}


constexpr int32_t TFT_HOR_RES = 240;                  // Ancho de pantalla.
constexpr int32_t TFT_VER_RES = 320;                  // Alto de pantalla.

constexpr size_t DRAW_BUF_SIZE = TFT_HOR_RES * TFT_VER_RES / 10 * (LV_COLOR_DEPTH / 8);   // Calcula el búfer gráfico.

static uint32_t draw_buf[DRAW_BUF_SIZE / sizeof(uint32_t)];     // Reserva memoria alineada para el búfer LVGL.
static FT6336U ft6336u(I2C_SDA, I2C_SCL, RST_N_PIN, INT_N_PIN); // Crea el objeto "ft6336u" táctil con sus conexiones físicas.
static TFT_eSPI tft;                                            // Crea el controlador gráfico TFT_eSPI "User_Setup.h".

static uint32_t my_tick(void)
{  
    return millis();                                  // Arduino proporciona este valor en milisegundos.
}

/*  ///////////////////////////////////////////////////////////
    // Copia cada área renderizada hacia la pantalla física. //
    ///////////////////////////////////////////////////////////  */

static void display_flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{  
    const uint32_t width = lv_area_get_width(area);   // Obtiene el ancho real del área renderizada.
    const uint32_t height = lv_area_get_height(area); // Obtiene la altura real del área renderizada.
  
    tft.startWrite();                                                           // Inicia una transferencia gráfica al controlador.
    tft.setAddrWindow(area->x1, area->y1, width, height);                       // Selecciona el área rectangular correspondiente.
    tft.pushColors(reinterpret_cast<uint16_t *>(pixels), width * height, true); // Envía todos los píxeles de esa área.
    tft.endWrite();                                                             // Finaliza la transferencia gráfica actual.
 
    lv_display_flush_ready(display);                                            // Informa a LVGL que el envío terminó.
}

/*  /////////////////////////////////////////////////////
    // Cambia el texto cuando ocurre un evento táctil. //
    /////////////////////////////////////////////////////  */

static void touch_event_cb(lv_event_t *event)
{
    lv_obj_t *label = static_cast<lv_obj_t *>(lv_event_get_user_data(event));   // Recupera la etiqueta asociada al botón.
                                                                                // Detecta cuando el usuario toca el botón.
    if (lv_event_get_code(event) == LV_EVENT_PRESSED) {   
        lv_label_set_text(label, "Tocando...");                                 // Informa visualmente que el toque está activo.
    }                                                                           // Detecta cuando el usuario levanta el dedo.
    else if (lv_event_get_code(event) == LV_EVENT_RELEASED) {
        lv_label_set_text(label, "Tocado");                                     // Confirma que el botón fue tocado.
    }
}

/*  /////////////////////////////////////////////////////////
    // Convierte las lecturas físicas en coordenadas LVGL. //
    /////////////////////////////////////////////////////////  */

static void my_touchpad_read(lv_indev_t *indev, lv_indev_data_t *data)
{   
    LV_UNUSED(indev);                                                            // "INPUT DEVICE" Este callback no necesita el objeto de entrada. 
    const FT6336U_TouchPointType touch = ft6336u.scan();                         // Obtiene los puntos táctiles actuales del controlador.
    const TouchPointType *point = nullptr;                                       // Inicializa la referencia al punto válido.

                                                                                  // Revisa los dos contactos admitidos por el controlador.
    for (uint8_t i = 0; i < 2; i++) {
                                                                                  // Selecciona el primer contacto que no esté liberado.
        if (touch.tp[i].status != release) {           
            point = &touch.tp[i];                                                 // Guarda el contacto seleccionado para procesarlo.
            break;                                                                // Termina la búsqueda después del primer toque.
        }
    }
                                                                                  // Informa a LVGL cuando no existe contacto activo.
    if (point == nullptr) {
        data->state = LV_INDEV_STATE_RELEASED;                                    // Marca el dispositivo táctil como liberado.
        return;                                                                   // Finaliza el callback sin enviar coordenadas.
    }
                                                                                  // Comprueba que las coordenadas estén dentro de pantalla.
    if (point->x < 0 || point->x >= TFT_HOR_RES || point->y < 0 || point->y >= TFT_VER_RES) { 
      data->state = LV_INDEV_STATE_RELEASED;                                    // Estado liberado      
        return;
    }
    data->state = LV_INDEV_STATE_PRESSED;                                          // Informa a LVGL que existe un toque activo.
    data->point.x = point->x;                                                      // Transfiere la coordenada "point = &touch.tp[i];"    
    data->point.y = point->y;                                                      // Transfiere la coordenada vertical calculada.
}

/*  //////////////////////////////////////////////////////////////
    // Inicializa la pantalla mediante el controlador TFT_eSPI. //
    ////////////////////////////////////////////////////////////// */

static void setup_display()
{
    
    tft.begin();                                                                   // Inicia el controlador físico TFT_eSPI.
    tft.setRotation(0);                                                            // Define la orientación compatible con las coordenadas.   
      lv_display_t *disp = lv_display_create(TFT_HOR_RES, TFT_VER_RES);            // Crea el dispositivo gráfico LVGL manualmente.
    if (disp == nullptr) {       
        Serial.println("LVGL display initialization failed");                      // Informa del fallo por el puerto serie.                                                                                   // Detiene la ejecución para evitar errores posteriores.
        while (true) {        
            delay(1000);                                                           // Evita consumir CPU continuamente durante el bloqueo.
        }
    }
                                                                                   // Asigna la función que escribe cada área renderizada. 
    lv_display_set_flush_cb(disp, display_flush);                                  
    lv_display_set_buffers(disp, draw_buf, nullptr, sizeof(draw_buf), LV_DISPLAY_RENDER_MODE_PARTIAL);  // Asigna el búfer gráfico parcial de LVGL.
}

/*  ///////////////////////////////////////////////////
    // Inicializa el panel táctil como entrada LVGL. //
    ///////////////////////////////////////////////////  */
     
static void setup_touch()
{   
    lv_indev_t *indev = lv_indev_create();                            // Crea un dispositivo de entrada para el tacto.
    if (indev == nullptr) {
        Serial.println("LVGL touch initialization failed");           // Informa del fallo por el puerto serie.
        while (true) {            
            delay(1000);                                              // Evita consumir CPU continuamente durante el bloqueo.
        }
    }   
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);                  // Indica que el dispositivo corresponde a un puntero. 
    lv_indev_set_read_cb(indev, my_touchpad_read);                    // Asocia la función que proporciona las coordenadas.
}

/*  //////////////////////////////////////////////////////////
    // Construye el botón interactivo mostrado en pantalla. //
    //////////////////////////////////////////////////////////  */
 
static lv_obj_t *play_pause_icon = nullptr;                           // Objeto play-pause
static lv_obj_t *track_label = nullptr;
static lv_obj_t *time_bar = nullptr;
static lv_obj_t *loop_button = nullptr;
static lv_obj_t *random_button = nullptr;
static bool play_pause_playing = false;
static bool loop_enabled = false;
static bool random_enabled = false;
static std::vector<String> music_tracks;
static size_t current_track = 0;

static bool is_music_file(const String &name)
{
    String lower_name = name;
    lower_name.toLowerCase();
    return lower_name.endsWith(".mp3") || lower_name.endsWith(".wav");
}

static void load_music_tracks()
{
    music_tracks.clear();
    if (!sd_card_is_mounted()) {
        return;
    }

    const std::list<FolderEntry> entries = folder_list("/music");
    for (const FolderEntry &entry : entries) {
        if (!entry.is_directory && is_music_file(entry.name)) {
            music_tracks.push_back(entry.name);
        }
    }
}

static void show_current_track()
{
    if (track_label == nullptr) {
        return;
    }

    if (music_tracks.empty()) {
        lv_label_set_text(track_label, "Sin pistas en /music");
        return;
    }

    if (current_track >= music_tracks.size()) {
        current_track = 0;
    }
    lv_label_set_text(track_label, music_tracks[current_track].c_str());
}

static void next_track()
{
    if (music_tracks.empty()) {
        show_current_track();
        return;
    }

    if (random_enabled && music_tracks.size() > 1) {
        size_t next = current_track;
        while (next == current_track) {
            next = random(music_tracks.size());
        }
        current_track = next;
    }
    else {
        current_track = (current_track + 1) % music_tracks.size();
    }
    show_current_track();
}

static void previous_track()
{
    if (music_tracks.empty()) {
        show_current_track();
        return;
    }

    if (current_track == 0) {
        current_track = music_tracks.size() - 1;
    }
    else {
        --current_track;
    }
    show_current_track();
}

static void start_current_track()
{
    if (music_tracks.empty()) {
        return;
    }

    send_audio_command(AudioCommandType::StartTrack, current_track);
}

static void control_event_cb(lv_event_t *event)
{
    const char *action = static_cast<const char *>(lv_event_get_user_data(event));
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    if (strcmp(action, "Play/Pause") == 0) {
        play_pause_playing = !play_pause_playing;
        lv_image_set_src(play_pause_icon,
                         play_pause_playing ? &img_pause : &img_play);
        if (!music_tracks.empty()) {
            if (!audio_started) {
                start_current_track();
                audio_started = true;
            }
            else {
                send_audio_command(AudioCommandType::PauseResume);
            }
        }
        Serial.println(play_pause_playing ? "Pause" : "Play");
    }
    else if (strcmp(action, "Anterior") == 0) {
        previous_track();
        if (play_pause_playing && audio_started) {
            start_current_track();
        }
        Serial.println("Anterior");
    }
    else if (strcmp(action, "Siguiente") == 0) {
        next_track();
        if (play_pause_playing && audio_started) {
            start_current_track();
        }
        Serial.println("Siguiente");
    }
    else if (strcmp(action, "Loop") == 0) {
        loop_enabled = !loop_enabled;
        send_audio_command(AudioCommandType::SetLoop, 0, loop_enabled);
        if (loop_enabled) {
            random_enabled = false;
            lv_obj_set_style_opa(random_button, LV_OPA_50, LV_PART_MAIN);
        }
        lv_obj_set_style_opa(loop_button, loop_enabled ? LV_OPA_COVER : LV_OPA_50, LV_PART_MAIN);
        Serial.println(loop_enabled ? "Loop activado" : "Loop desactivado");
    }
    else if (strcmp(action, "Random") == 0) {
        random_enabled = !random_enabled;
        if (random_enabled) {
            loop_enabled = false;
            send_audio_command(AudioCommandType::SetLoop, 0, false);
            lv_obj_set_style_opa(loop_button, LV_OPA_50, LV_PART_MAIN);
        }
        lv_obj_set_style_opa(random_button, random_enabled ? LV_OPA_COVER : LV_OPA_50, LV_PART_MAIN);
        Serial.println(random_enabled ? "Random activado" : "Random desactivado");
    }
    else {
        Serial.println(action);
    }
}

static lv_obj_t *create_control_button(lv_obj_t *parent, const lv_image_dsc_t *image,
                                       const char *action, uint16_t scale)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_size(button, 44, 44);
    lv_obj_set_style_bg_opa(button, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(button, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(button, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);

    lv_obj_t *icon = lv_image_create(button);
    lv_image_set_src(icon, image);
    lv_image_set_scale(icon, scale);
    lv_obj_center(icon);
    lv_obj_add_event_cb(button, control_event_cb, LV_EVENT_CLICKED, const_cast<char *>(action));
    return button;
}

static lv_obj_t *create_control_button_with_icon(lv_obj_t *parent,
                                                 const lv_image_dsc_t *image,
                                                 const char *action,
                                                 uint16_t scale,
                                                 lv_obj_t **icon_out)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_size(button, 56, 56);
    lv_obj_set_style_bg_opa(button, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(button, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(button, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);

    lv_obj_t *icon = lv_image_create(button);
    lv_image_set_src(icon, image);
    lv_image_set_scale(icon, scale);
    lv_obj_center(icon);
    *icon_out = icon;
    lv_obj_add_event_cb(button, control_event_cb, LV_EVENT_CLICKED, const_cast<char *>(action));
    return button;
}

static void volume_event_cb(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_VALUE_CHANGED) {
        lv_obj_t *slider = lv_event_get_target_obj(event);
        const int volume = constrain(map(lv_slider_get_value(slider), 0, 100, 0, 21), 0, 21);
        send_audio_command(AudioCommandType::SetVolume, 0, volume);
        Serial.printf("Volumen: %d\n", lv_slider_get_value(slider));
    }
}

static void audio_init()
{
    pinMode(AP_ENABLE_PIN, OUTPUT);
    digitalWrite(AP_ENABLE_PIN, LOW);

    Wire.begin(I2C_SDA, I2C_SCL, 400000);
    es8311_i2s.setPins(I2S_BCK_PIN, I2S_WS_PIN, I2S_DOUT_PIN, I2S_DINT_PIN, I2S_MCK_PIN);
    if (!es8311_i2s.begin(I2S_MODE_STD, 44100, I2S_DATA_BIT_WIDTH_16BIT,
                          I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_LEFT)) {
        Serial.println("Failed to initialize I2S bus!");
    }

    if (es8311_codec_init() != ESP_OK) {
        Serial.println("ES8311 init failed!");
    }

    audio.setPinout(I2S_BCK_PIN, I2S_WS_PIN, I2S_DOUT_PIN, I2S_MCK_PIN);
    audio.setVolumeSteps(21);
    audio.setVolume(2);
}

static void audio_task(void *)
{
    uint32_t last_status_ms = 0;
    AudioCommand command;

    for (;;) {
        while (xQueueReceive(audio_command_queue, &command, 0) == pdTRUE) {
            switch (command.type) {
                case AudioCommandType::StartTrack:
                    if (command.track < music_tracks.size()) {
                        audio.stopSong();
                        vTaskDelay(pdMS_TO_TICKS(20));
                        char path[300];
                        snprintf(path, sizeof(path), "/music/%s",
                                 music_tracks[command.track].c_str());
                        if (audio.connecttoFS(SD_MMC, path)) {
                            Serial.printf("Reproduciendo: %s\n",
                                          music_tracks[command.track].c_str());
                        }
                        else {
                            Serial.printf("No se pudo abrir: %s\n",
                                          music_tracks[command.track].c_str());
                        }
                    }
                    break;
                case AudioCommandType::PauseResume:
                    audio.pauseResume();
                    break;
                case AudioCommandType::SetVolume:
                    audio.setVolume(command.value);
                    break;
                case AudioCommandType::SetLoop:
                    audio.setFileLoop(command.value != 0);
                    break;
            }
        }

        audio.loop();

        const uint32_t now = millis();
        if (now - last_status_ms >= 50) {
            AudioStatus status{
                audio.getAudioFileDuration(),
                audio.getAudioCurrentTime()
            };
            xQueueOverwrite(audio_status_queue, &status);
            last_status_ms = now;
        }

        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

static void create_music_controls()
{
    lv_obj_t *volume_label = lv_label_create(lv_screen_active());
    lv_label_set_text(volume_label, "Volumen");
    lv_obj_align(volume_label, LV_ALIGN_TOP_MID, 0, 15);

    lv_obj_t *volume = lv_slider_create(lv_screen_active());
    lv_obj_set_size(volume, 200, 8);
    lv_obj_align(volume, LV_ALIGN_TOP_MID, 0, 43);
    lv_slider_set_range(volume, 0, 100);
    lv_slider_set_value(volume, 50, LV_ANIM_OFF);
    lv_obj_add_event_cb(volume, volume_event_cb, LV_EVENT_VALUE_CHANGED, nullptr);

    track_label = lv_label_create(lv_screen_active());
    lv_label_set_text(track_label, "Sin pistas en /music");
    lv_obj_set_width(track_label, 220);
    lv_label_set_long_mode(track_label, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(track_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align(track_label, LV_ALIGN_CENTER, 0, -42);

    lv_obj_t *row = lv_obj_create(lv_screen_active());
    lv_obj_set_size(row, 240, 52);
    lv_obj_align(row, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_scrollable(row, false);
    lv_obj_set_scroll_dir(row, LV_DIR_NONE);
    lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);

    loop_button = create_control_button(row, &img_loop, "Loop", 256);
    lv_obj_set_style_opa(loop_button, LV_OPA_50, LV_PART_MAIN);
    create_control_button(row, &img_prev, "Anterior", 150);
    create_control_button_with_icon(row, &img_play, "Play/Pause", 180, &play_pause_icon);
    create_control_button(row, &img_next, "Siguiente", 150);
    random_button = create_control_button(row, &img_rnd, "Random", 256);
    lv_obj_set_style_opa(random_button, LV_OPA_50, LV_PART_MAIN);

    time_bar = lv_bar_create(lv_screen_active());
    lv_obj_set_size(time_bar, 200, 8);
    lv_obj_align(time_bar, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_bar_set_range(time_bar, 0, 100);
    lv_bar_set_value(time_bar, 0, LV_ANIM_OFF);
}

/*  /////////////////////////////////////////////////////
    //  Ejecuta una sola vez la configuración inicial. //
    /////////////////////////////////////////////////////  */

void setup()
{                                 
    Serial.begin(115200);                               // Inicia la comunicación serie para mensajes. 
    randomSeed(millis());
    audio_command_queue = xQueueCreate(12, sizeof(AudioCommand));
    audio_status_queue = xQueueCreate(1, sizeof(AudioStatus));
    sd_card_init(SD_SCK_PIN, SD_CMD_PIN, SD_D0_PIN,
                 SD_D1_PIN, SD_D2_PIN, SD_D3_PIN);
    load_music_tracks();
    audio_init();
    ft6336u.begin();                                    // Inicializa el controlador táctil FT6336U.
    lv_init();                                          // Inicializa el sistema interno de LVGL.    
    lv_tick_set_cb(my_tick);                            // Registra la función que proporciona el tiempo.  
    setup_display();                                    // Configura correctamente el dispositivo gráfico.    
    setup_touch();                                      // Configura correctamente el dispositivo táctil.
    music_controls_init();                              // Inicializa los descriptores de los iconos.
    create_music_controls();                            // Crea los controles musicales en línea.
    show_current_track();
    xTaskCreatePinnedToCore(audio_task, "Audio", 8192, nullptr, 3,
                            nullptr, 0);
}

/*  //////////////////////////////////////////////////////
    //  Ejecuta continuamente el procesamiento de LVGL. //
    //////////////////////////////////////////////////////  */

void loop()
{
    AudioStatus status;
    if (time_bar != nullptr && audio_status_queue != nullptr &&
        xQueueReceive(audio_status_queue, &status, 0) == pdTRUE) {
        const int progress = status.duration > 0
                           ? constrain(map(static_cast<long>(status.position), 0,
                                           static_cast<long>(status.duration), 0, 100),
                                       0, 100)
                           : 0;
        lv_bar_set_value(time_bar, progress, LV_ANIM_OFF);
    }
    lv_timer_handler();                                 // Procesa temporizadores y eventos pendientes.
    vTaskDelay(pdMS_TO_TICKS(2));
}
