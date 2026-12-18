
#include <lvgl.h>                                     // Biblioteca gráfica.
#include "FT6336U.h"                                  // Biblioteca panel táctil.
#include <TFT_eSPI.h>                                 // Bibliotea pantalla.


constexpr uint8_t I2C_SCL = 15;                       // Pines I2C panel táctil FT6336U
constexpr uint8_t I2C_SDA = 16;
constexpr uint8_t INT_N_PIN = 17;
constexpr uint8_t RST_N_PIN = 18;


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
            Serial.println(touch.tp[0].x);
            Serial.println(touch.tp[0].y);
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
 
static void create_touch_button()
{    
    lv_obj_t *button = lv_button_create(lv_screen_active());        // Crea el botón sobre la pantalla activa.
    lv_obj_set_size(button, 140, 60);                               // Define las dimensiones visibles del botón.   
    lv_obj_align(button, LV_ALIGN_CENTER, 0, 0);                    // Centra el botón dentro de la pantalla.   
    lv_obj_t *label = lv_label_create(button);                      // Crea una etiqueta dentro del botón.   
    lv_label_set_text(label, "Toca aqui");                          // Define el texto inicial mostrado al usuario.   
    lv_obj_center(label);                                           // Centra el texto dentro del botón.  
    lv_obj_add_event_cb(button, touch_event_cb, LV_EVENT_PRESSED, label);   // Ejecuta el callback cuando comienza el toque.  
    lv_obj_add_event_cb(button, touch_event_cb, LV_EVENT_RELEASED, label);  // Ejecuta el callback cuando termina el toque.
}

/*  /////////////////////////////////////////////////////
    //  Ejecuta una sola vez la configuración inicial. //
    /////////////////////////////////////////////////////  */

void setup()
{                                 
    Serial.begin(115200);                               // Inicia la comunicación serie para mensajes. 
    ft6336u.begin();                                    // Inicializa el controlador táctil FT6336U.
    lv_init();                                          // Inicializa el sistema interno de LVGL.    
    lv_tick_set_cb(my_tick);                            // Registra la función que proporciona el tiempo.  
    setup_display();                                    // Configura correctamente el dispositivo gráfico.    
    setup_touch();                                      // Configura correctamente el dispositivo táctil.                                                  
    create_touch_button();                              // Crea el ejemplo de interfaz táctil.
}

/*  //////////////////////////////////////////////////////
    //  Ejecuta continuamente el procesamiento de LVGL. //
    //////////////////////////////////////////////////////  */

void loop()
{   
    lv_timer_handler();                                 // Procesa temporizadores y eventos pendientes.
    delay(5);                                           // Reduce la carga de CPU entre cada actualización.
}
