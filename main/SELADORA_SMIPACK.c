#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "esp_http_server.h"
#include "esp_timer.h"

#define WIFI_SSID "SELADORA_SMIPACK"
#define WIFI_PASS "12345678"
#define WIFI_CHANNEL 1
#define MAX_CONNECTIONS 4

static const char *TAG = "SELADORA";
static int T1 = 0;  // Variável T1
static float tempo_prensa = 4.5;      // Tempo de prensa em segundos
static float tempo_expulsao = 7.0;    // Tempo de expulsão em segundos
static float atraso_abertura = 0.2;   // Atraso de abertura em segundos
static float tempo_refrigeracao = 3.0; // Tempo de refrigeração em segundos
static bool refrigeracao_habilitada = true; // Habilitar/desabilitar refrigeração
static uint32_t unidades_produzidas = 0;  // Contador de produção

// Estado das saídas
static volatile int do1_state = 0;
static volatile int do2_state = 0;
static volatile int do3_state = 0;
static volatile int do4_state = 0;
static volatile int do5_state = 0;
static volatile int do6_state = 0;
static volatile int do7_state = 0;
static volatile int do8_state = 0;

// Flags de interrupção para as entradas
static volatile bool in1_triggered = false;
static volatile bool in2_triggered = false;
static volatile bool in3_triggered = false;
static volatile bool in4_triggered = false;

// Timers com interrupção
static esp_timer_handle_t timer1_handle = NULL;
static esp_timer_handle_t timer2_handle = NULL;
static esp_timer_handle_t timer3_handle = NULL;
static volatile bool timer1_triggered = false;
static volatile bool timer2_triggered = false;
static volatile bool timer3_triggered = false;
static uint64_t timer1_period_us = 1000000; // 1 segundo padrão (em microssegundos)
static uint64_t timer2_period_us = 2000000; // 2 segundos padrão (em microssegundos)
static uint64_t timer3_period_us = 3000000; // 3 segundos padrão (em microssegundos)

#define IN1_botao_start 13  //botao start
#define IN2_chave_nivel_baixo 14
#define IN3_chave_nivel_alto 27
#define IN4_chave_aux 26
#define IN5 36
#define IN6 39
#define IN7 34
#define IN8 35

#define DO1_motor_braco 21
#define DO2_motor_esteira 19
#define DO3_bomba_refri 18
#define DO4_aquecedor 5
#define DO5 32
#define DO6 33
#define DO7 25
#define DO8 23

// Handlers de interrupção (ISR)
static void IRAM_ATTR in1_isr_handler(void* arg)
{
    in1_triggered = true;
}

static void IRAM_ATTR in2_isr_handler(void* arg)
{
    in2_triggered = true;
}

static void IRAM_ATTR in3_isr_handler(void* arg)
{
    in3_triggered = true;
}

static void IRAM_ATTR in4_isr_handler(void* arg)
{
    in4_triggered = true;
}

// Handlers de interrupção dos timers
static void timer1_callback(void* arg)
{
    timer1_triggered = true;
}

static void timer2_callback(void* arg)
{
    timer2_triggered = true;
}

static void timer3_callback(void* arg)
{
    timer3_triggered = true;
}

// Funções para controle dos timers
void start_timer1(float period_seconds)
{
    if (timer1_handle != NULL) {
        esp_timer_stop(timer1_handle);
        timer1_period_us = (uint64_t)(period_seconds * 1000000);
        esp_timer_start_once(timer1_handle, timer1_period_us);  // Disparo único
        ESP_LOGI(TAG, "Timer 1 iniciado: %.2f s (one-shot)", period_seconds);
    }
}

void stop_timer1(void)
{
    if (timer1_handle != NULL) {
        esp_timer_stop(timer1_handle);
        ESP_LOGI(TAG, "Timer 1 parado");
    }
}

void start_timer2(float period_seconds)
{
    if (timer2_handle != NULL) {
        esp_timer_stop(timer2_handle);
        timer2_period_us = (uint64_t)(period_seconds * 1000000);
        esp_timer_start_once(timer2_handle, timer2_period_us);  // Disparo único
        ESP_LOGI(TAG, "Timer 2 iniciado: %.2f s (one-shot)", period_seconds);
    }
}

void stop_timer2(void)
{
    if (timer2_handle != NULL) {
        esp_timer_stop(timer2_handle);
        ESP_LOGI(TAG, "Timer 2 parado");
    }
}

void start_timer3(float period_seconds)
{
    if (timer3_handle != NULL) {
        esp_timer_stop(timer3_handle);
        timer3_period_us = (uint64_t)(period_seconds * 1000000);
        esp_timer_start_once(timer3_handle, timer3_period_us);  // Disparo único
        ESP_LOGI(TAG, "Timer 3 iniciado: %.2f s (one-shot)", period_seconds);
    }
}

void stop_timer3(void)
{
    if (timer3_handle != NULL) {
        esp_timer_stop(timer3_handle);
        ESP_LOGI(TAG, "Timer 3 parado");
    }
}

enum  estado_maquina {
    PARADO,
    ABAIXANDO,
    SELANDO,
    ESPERA_ATRASO,
    EXPULSANDO,
    ESPERA_BRACO_LEVANTAR,
    REFRIGERANDO
};

static enum estado_maquina estado = PARADO;

// Função para obter nome do estado como string
const char* get_estado_nome(void)
{
    switch (estado) {
        case PARADO: return "PARADO";
        case ABAIXANDO: return "ABAIXANDO";
        case SELANDO: return "SELANDO";
        case ESPERA_ATRASO: return "ESPERA_ATRASO";
        case EXPULSANDO: return "EXPULSANDO";
        case ESPERA_BRACO_LEVANTAR: return "ESPERA_BRACO_LEVANTAR";
        case REFRIGERANDO: return "REFRIGERANDO";
        default: return "DESCONHECIDO";
    }
}












void stateMachine()
{


    switch (estado) {
        case PARADO:
            gpio_set_level(DO1_motor_braco, 0);
            gpio_set_level(DO2_motor_esteira, 0);
            gpio_set_level(DO3_bomba_refri, 0);
            gpio_set_level(DO4_aquecedor, 0);

            if (gpio_get_level(IN1_botao_start) == 0) {
                
                estado = ABAIXANDO;
                ESP_LOGI(TAG, "ESTADO ----> ABAIXANDO");
            }
            break;

        case ABAIXANDO:
            if(gpio_get_level(IN2_chave_nivel_baixo) == 1){
                
                gpio_set_level(DO1_motor_braco, 1);
                
            }
            else{
                gpio_set_level(DO1_motor_braco, 0);
                
                estado = SELANDO;
                start_timer1(tempo_prensa);
                ESP_LOGI(TAG, "ESTADO ----> SELANDO");
            }

            break;
        case SELANDO:
            //LIGA RESISTENCIA
            gpio_set_level(DO4_aquecedor, 1);
            // COMECA A CONTAR O TEMPO DE AQUECIMENTO/PRENSA
            if(timer1_triggered){
                timer1_triggered = false;
                gpio_set_level(DO4_aquecedor, 0);
                estado = ESPERA_ATRASO;
                start_timer2(atraso_abertura);
                ESP_LOGI(TAG, "ESTADO ----> ESPERA_ATRASO");
            }
            
            //AGUARDA O TEMPO DE PRENSA


        
            break;
            case ESPERA_ATRASO:
                if(timer2_triggered){
                    timer2_triggered = false;
                    // 2 - MOTOR ESTEIRA IRA FUNCIONAR
                    gpio_set_level(DO2_motor_esteira, 1);
                    estado = EXPULSANDO;
                    start_timer3(tempo_expulsao);
                    ESP_LOGI(TAG, "ESTADO ----> EXPULSANDO");
                }
                //1 - MOTOR DO BRACO IRA LEVANTAR
                gpio_set_level(DO1_motor_braco, 1);
                

                if(refrigeracao_habilitada){
                    //LIGA BOMBA DE REFRIGERACAO
                    gpio_set_level(DO3_bomba_refri, 1);
                    //start_timer3(tempo_refrigeracao);
                }
            break;


        case EXPULSANDO:
            // Monitorar sensor de nível alto
            if (in3_triggered) {
                in3_triggered = false;
                gpio_set_level(DO1_motor_braco, 0);  // Desliga o braço
                //ESP_LOGI(TAG, "Sensor de nível alto acionado - braço desligado");
            }
           
            if(timer3_triggered){
                timer3_triggered = false;
                gpio_set_level(DO2_motor_esteira, 0);
                unidades_produzidas++;
                estado = ESPERA_BRACO_LEVANTAR;
                ESP_LOGI(TAG, "ESTADO ----> ESPERA_BRACO_LEVANTAR");
            }
          
            break;

        case ESPERA_BRACO_LEVANTAR:
            // Aguarda o braço levantar completamente
            if (gpio_get_level(IN3_chave_nivel_alto) == 0 || gpio_get_level(DO1_motor_braco) == 0  ) {
                gpio_set_level(DO1_motor_braco, 0);  // Desliga o braço
                estado = PARADO;
                ESP_LOGI(TAG, "ESTADO ----> PARADO");
            }
            break;
        

        default:
            estado = PARADO;
            break;
    }
}


























// Funções para salvar/carregar parâmetros da NVS
static void salvar_parametros_nvs(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("storage", NVS_READWRITE, &nvs_handle);
    if (err == ESP_OK) {
        nvs_set_i32(nvs_handle, "T1", T1);
        
        // Converter floats para int32 (multiplicar por 1000 para preservar 3 casas decimais)
        nvs_set_i32(nvs_handle, "tempo_prensa", (int32_t)(tempo_prensa * 1000));
        nvs_set_i32(nvs_handle, "tempo_expuls", (int32_t)(tempo_expulsao * 1000));
        nvs_set_i32(nvs_handle, "atraso_abert", (int32_t)(atraso_abertura * 1000));
        nvs_set_i32(nvs_handle, "tempo_refrig", (int32_t)(tempo_refrigeracao * 1000));
        nvs_set_i32(nvs_handle, "refrig_habil", refrigeracao_habilitada ? 1 : 0);
        
        nvs_commit(nvs_handle);
        nvs_close(nvs_handle);
        ESP_LOGI(TAG, "Parâmetros salvos na NVS");
    } else {
        ESP_LOGE(TAG, "Erro ao abrir NVS para escrita");
    }
}

static void carregar_parametros_nvs(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("storage", NVS_READONLY, &nvs_handle);
    if (err == ESP_OK) {
        int32_t temp_val;
        
        if (nvs_get_i32(nvs_handle, "T1", &temp_val) == ESP_OK) {
            T1 = temp_val;
        }
        
        if (nvs_get_i32(nvs_handle, "tempo_prensa", &temp_val) == ESP_OK) {
            tempo_prensa = temp_val / 1000.0;
        }
        
        if (nvs_get_i32(nvs_handle, "tempo_expuls", &temp_val) == ESP_OK) {
            tempo_expulsao = temp_val / 1000.0;
        }
        
        if (nvs_get_i32(nvs_handle, "atraso_abert", &temp_val) == ESP_OK) {
            atraso_abertura = temp_val / 1000.0;
        }
        
        if (nvs_get_i32(nvs_handle, "tempo_refrig", &temp_val) == ESP_OK) {
            tempo_refrigeracao = temp_val / 1000.0;
        }
        
        if (nvs_get_i32(nvs_handle, "refrig_habil", &temp_val) == ESP_OK) {
            refrigeracao_habilitada = (temp_val != 0);
        }
        
        nvs_close(nvs_handle);
        ESP_LOGI(TAG, "Parâmetros carregados da NVS");
    } else {
        ESP_LOGI(TAG, "NVS não contém parâmetros salvos, usando valores padrão");
    }
}

static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                                int32_t event_id, void* event_data)
{
    if (event_id == WIFI_EVENT_AP_STACONNECTED) {
        wifi_event_ap_staconnected_t* event = (wifi_event_ap_staconnected_t*) event_data;
        ESP_LOGI(TAG, "Dispositivo conectado, MAC:" MACSTR, MAC2STR(event->mac));
    } else if (event_id == WIFI_EVENT_AP_STADISCONNECTED) {
        wifi_event_ap_stadisconnected_t* event = (wifi_event_ap_stadisconnected_t*) event_data;
        ESP_LOGI(TAG, "Dispositivo desconectado, MAC:" MACSTR, MAC2STR(event->mac));
    }
}

void wifi_init_softap(void)
{
    // Inicializar NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // Inicializar stack TCP/IP
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();

    // Configuração Wi-Fi padrão
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    // Registrar eventos
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &wifi_event_handler,
                                                        NULL,
                                                        NULL));

    // Configurar Access Point
    wifi_config_t wifi_config = {
        .ap = {
            .ssid = WIFI_SSID,
            .ssid_len = strlen(WIFI_SSID),
            .channel = WIFI_CHANNEL,
            .password = WIFI_PASS,
            .max_connection = MAX_CONNECTIONS,
            .authmode = WIFI_AUTH_WPA_WPA2_PSK
        },
    };

    if (strlen(WIFI_PASS) == 0) {
        wifi_config.ap.authmode = WIFI_AUTH_OPEN;
    }

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "Wi-Fi AP iniciado. SSID:%s Password:%s Canal:%d",
             WIFI_SSID, WIFI_PASS, WIFI_CHANNEL);
}

// Página HTML inicial (Dashboard)
static const char* html_dashboard = 
"<!DOCTYPE html>"
"<html>"
"<head>"
"<meta charset='UTF-8'>"
"<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
"<title>SELADORA SMIPACK</title>"
"<style>"
"body { font-family: Arial; margin: 0; padding: 20px; background: linear-gradient(135deg, #667eea 0%%, #764ba2 100%%); min-height: 100vh; }"
"h1 { color: white; text-align: center; margin-bottom: 30px; }"
".container { background: white; padding: 30px; border-radius: 15px; max-width: 500px; margin: auto; box-shadow: 0 10px 30px rgba(0,0,0,0.3); }"
".counter { text-align: center; margin: 40px 0; }"
".counter-label { font-size: 18px; color: #666; margin-bottom: 10px; }"
".counter-value { font-size: 72px; font-weight: bold; color: #667eea; }"
".counter-unit { font-size: 24px; color: #999; margin-top: 10px; }"
".btn { display: block; width: 100%%; padding: 20px; font-size: 18px; background: #667eea; color: white; border: none; border-radius: 10px; cursor: pointer; margin: 10px 0; text-decoration: none; text-align: center; box-sizing: border-box; }"
".btn:hover { background: #5568d3; }"
".btn-secondary { background: #95a5a6; }"
".btn-secondary:hover { background: #7f8c8d; }"
"</style>"
"</head>"
"<body>"
"<h1>📦 SELADORA SMIPACK</h1>"
"<div class='container'>"
"<div class='counter'>"
"<div class='counter-label'>Unidades Produzidas</div>"
"<div class='counter-value' id='unidades'>0</div>"
"<div class='counter-unit'>unidades</div>"
"</div>"
"<div style='text-align: center; margin: 20px 0; padding: 15px; background: #f8f9fa; border-radius: 10px;'>"
"<div style='font-size: 14px; color: #666; margin-bottom: 5px;'>Estado da Máquina</div>"
"<div id='estado' style='font-size: 20px; font-weight: bold; color: #667eea;'>PARADO</div>"
"</div>"
"<a href='/parametros' class='btn'>⚙️ Configurar Parâmetros</a>"
"<a href='/monitorar' class='btn'>📊 Monitorar Entradas</a>"
"<a href='/reset' class='btn btn-secondary' onclick='return confirm(\"Deseja realmente zerar o contador?\")'>🔄 Zerar Contador</a>"
"</div>"
"<script>"
"var evtSource = new EventSource('/events');"
"evtSource.onmessage = function(evt) {"
"  var data = JSON.parse(evt.data);"
"  if (data.unidades !== undefined) {"
"    document.getElementById('unidades').textContent = data.unidades;"
"  }"
"  if (data.estado !== undefined) {"
"    document.getElementById('estado').textContent = data.estado;"
"  }"
"};"
"evtSource.onerror = function() {"
"  setTimeout(function() { location.reload(); }, 2000);"
"};"
"</script>"
"</body>"
"</html>";

// Página HTML de monitoramento
static const char* html_monitor = 
"<!DOCTYPE html>"
"<html>"
"<head>"
"<meta charset='UTF-8'>"
"<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
"<title>Monitor - SELADORA SMIPACK</title>"
"<style>"
"body { font-family: Arial; margin: 0; padding: 20px; background: linear-gradient(135deg, #667eea 0%%, #764ba2 100%%); min-height: 100vh; }"
"h1 { color: white; text-align: center; margin-bottom: 30px; }"
".container { background: white; padding: 20px; border-radius: 15px; max-width: 600px; margin: auto; box-shadow: 0 10px 30px rgba(0,0,0,0.3); }"
".btn-back { background: #95a5a6; text-decoration: none; display: block; text-align: center; margin-bottom: 20px; padding: 10px; border-radius: 8px; color: white; }"
".btn-back:hover { background: #7f8c8d; }"
".io-grid { display: grid; grid-template-columns: 1fr 1fr; gap: 15px; margin: 20px 0; }"
".io-item { padding: 15px; border-radius: 8px; text-align: center; transition: all 0.3s; }"
".io-label { font-weight: bold; font-size: 16px; margin-bottom: 8px; }"
".io-status { font-size: 28px; margin: 10px 0; }"
".input-off { background: #ecf0f1; border: 2px solid #bdc3c7; }"
".input-on { background: #2ecc71; border: 2px solid #27ae60; color: white; }"
".output-off { background: #ecf0f1; border: 2px solid #bdc3c7; }"
".output-on { background: #3498db; border: 2px solid #2980b9; color: white; }"
"h2 { color: #333; border-bottom: 2px solid #667eea; padding-bottom: 10px; margin-top: 30px; }"
".status-bar { text-align: center; padding: 10px; background: #f8f9fa; border-radius: 5px; margin-bottom: 15px; }"
".connected { color: #27ae60; }"
".disconnected { color: #e74c3c; }"
"</style>"
"</head>"
"<body>"
"<h1>📊 Monitor de I/O</h1>"
"<div class='container'>"
"<a href='/' class='btn-back'>← Voltar ao Dashboard</a>"
"<div class='status-bar'><span id='status' class='disconnected'>Conectando...</span></div>"
"<h2>Entradas Digitais</h2>"
"<div class='io-grid'>"
"<div class='io-item input-off' id='in1'><div class='io-label'>IN1</div><div class='io-status'>OFF</div></div>"
"<div class='io-item input-off' id='in2'><div class='io-label'>IN2</div><div class='io-status'>OFF</div></div>"
"<div class='io-item input-off' id='in3'><div class='io-label'>IN3</div><div class='io-status'>OFF</div></div>"
"<div class='io-item input-off' id='in4'><div class='io-label'>IN4</div><div class='io-status'>OFF</div></div>"
"<div class='io-item input-off' id='in5'><div class='io-label'>IN5</div><div class='io-status'>OFF</div></div>"
"<div class='io-item input-off' id='in6'><div class='io-label'>IN6</div><div class='io-status'>OFF</div></div>"
"<div class='io-item input-off' id='in7'><div class='io-label'>IN7</div><div class='io-status'>OFF</div></div>"
"<div class='io-item input-off' id='in8'><div class='io-label'>IN8</div><div class='io-status'>OFF</div></div>"
"</div>"
"<h2>Saídas Digitais</h2>"
"<div class='io-grid'>"
"<div class='io-item output-off' id='do1'><div class='io-label'>DO1</div><div class='io-status'>OFF</div></div>"
"<div class='io-item output-off' id='do2'><div class='io-label'>DO2</div><div class='io-status'>OFF</div></div>"
"<div class='io-item output-off' id='do3'><div class='io-label'>DO3</div><div class='io-status'>OFF</div></div>"
"<div class='io-item output-off' id='do4'><div class='io-label'>DO4</div><div class='io-status'>OFF</div></div>"
"<div class='io-item output-off' id='do5'><div class='io-label'>DO5</div><div class='io-status'>OFF</div></div>"
"<div class='io-item output-off' id='do6'><div class='io-label'>DO6</div><div class='io-status'>OFF</div></div>"
"<div class='io-item output-off' id='do7'><div class='io-label'>DO7</div><div class='io-status'>OFF</div></div>"
"<div class='io-item output-off' id='do8'><div class='io-label'>DO8</div><div class='io-status'>OFF</div></div>"
"</div>"
"</div>"
"<script>"
"var evtSource = new EventSource('/events');"
"evtSource.onmessage = function(evt) {"
"  var data = JSON.parse(evt.data);"
"  updateIO('in1', data.in1, 'input');"
"  updateIO('in2', data.in2, 'input');"
"  updateIO('in3', data.in3, 'input');"
"  updateIO('in4', data.in4, 'input');"
"  updateIO('in5', data.in5, 'input');"
"  updateIO('in6', data.in6, 'input');"
"  updateIO('in7', data.in7, 'input');"
"  updateIO('in8', data.in8, 'input');"
"  updateIO('do1', data.do1, 'output');"
"  updateIO('do2', data.do2, 'output');"
"  updateIO('do3', data.do3, 'output');"
"  updateIO('do4', data.do4, 'output');"
"  updateIO('do5', data.do5, 'output');"
"  updateIO('do6', data.do6, 'output');"
"  updateIO('do7', data.do7, 'output');"
"  updateIO('do8', data.do8, 'output');"
"  document.getElementById('status').textContent = '🟢 Conectado';"
"  document.getElementById('status').className = 'connected';"
"};"
"evtSource.onerror = function() {"
"  document.getElementById('status').textContent = '🔴 Desconectado';"
"  document.getElementById('status').className = 'disconnected';"
"};"
"function updateIO(id, state, type) {"
"  var elem = document.getElementById(id);"
"  var status = elem.querySelector('.io-status');"
"  elem.className = 'io-item ' + type + (state ? '-on' : '-off');"
"  status.textContent = state ? 'ON' : 'OFF';"
"}"
"</script>"
"</body>"
"</html>";

// Página HTML
static const char* html_page = 
"<!DOCTYPE html>"
"<html>"
"<head>"
"<meta charset='UTF-8'>"
"<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
"<title>Parâmetros - SELADORA SMIPACK</title>"
"<style>"
"body { font-family: Arial; margin: 0; padding: 20px; background: linear-gradient(135deg, #667eea 0%%, #764ba2 100%%); min-height: 100vh; }"
"h1 { color: white; text-align: center; margin-bottom: 30px; }"
".container { background: white; padding: 20px; border-radius: 15px; max-width: 600px; margin: auto; box-shadow: 0 10px 30px rgba(0,0,0,0.3); }"
".param { background: #f8f9fa; padding: 15px; margin: 10px 0; border-radius: 8px; border-left: 4px solid #667eea; }"
".param-name { font-weight: bold; color: #333; margin-bottom: 5px; }"
".param-value { font-size: 24px; color: #667eea; margin: 10px 0; }"
"input[type='number'] { width: 100%%; padding: 10px; font-size: 16px; margin: 5px 0; border: 2px solid #ddd; border-radius: 5px; box-sizing: border-box; }"
"button { width: 100%%; padding: 15px; font-size: 18px; background: #667eea; color: white; border: none; border-radius: 8px; cursor: pointer; margin-top: 10px; }"
"button:hover { background: #5568d3; }"
".btn-back { background: #95a5a6; text-decoration: none; display: block; text-align: center; margin-bottom: 20px; }"
".btn-back:hover { background: #7f8c8d; }"
".footer { text-align: center; margin-top: 20px; color: white; font-size: 12px; }"
"</style>"
"</head>"
"<body>"
"<h1>⚙️ Parâmetros</h1>"
"<div class='container'>"
"<a href='/' class='btn-back' style='padding: 10px; border-radius: 8px; color: white;'>← Voltar ao Dashboard</a>"
"<form action='/set' method='get'>"
"<div class='param'>"
"<div class='param-name'>Tempo de Prensa (segundos)</div>"
"<div class='param-value'>%.2f</div>"
"<input type='number' name='prensa' step='0.1' placeholder='Novo tempo de prensa'>"
"</div>"
"<div class='param'>"
"<div class='param-name'>Tempo de Expulsão (segundos)</div>"
"<div class='param-value'>%.2f</div>"
"<input type='number' name='expulsao' step='0.1' placeholder='Novo tempo de expulsão'>"
"</div>"
"<div class='param'>"
"<div class='param-name'>Atraso de Abertura (segundos)</div>"
"<div class='param-value'>%.2f</div>"
"<input type='number' name='atraso' step='0.01' placeholder='Novo atraso de abertura'>"
"</div>"
"<div class='param'>"
"<div class='param-name'>Refrigeração Habilitada</div>"
"<div class='param-value'>%s</div>"
"<select name='refrig_hab' style='width: 100%%; padding: 10px; font-size: 16px; margin: 5px 0; border: 2px solid #ddd; border-radius: 5px;'>"
"<option value='1' %s>Sim</option>"
"<option value='0' %s>Não</option>"
"</select>"
"</div>"
"<button type='submit'>💾 Salvar Parâmetros</button>"
"</form>"
"</div>"
"</body>"
"</html>";

// Handler para dashboard (página inicial)
static esp_err_t dashboard_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "Dashboard acessado");
    httpd_resp_send(req, html_dashboard, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

// Handler para página de parâmetros
static esp_err_t parametros_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "Página de parâmetros acessada");
    
    char *response = malloc(4096);
    if (response == NULL) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
    
    snprintf(response, 4096, html_page, tempo_prensa, tempo_expulsao, atraso_abertura,
             refrigeracao_habilitada ? "Sim" : "Não",
             refrigeracao_habilitada ? "selected" : "",
             !refrigeracao_habilitada ? "selected" : "");
    httpd_resp_send(req, response, HTTPD_RESP_USE_STRLEN);
    free(response);
    
    return ESP_OK;
}

// Handler para página de monitoramento
static esp_err_t monitor_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "Página de monitoramento acessada");
    httpd_resp_send(req, html_monitor, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

// Handler para Server-Sent Events
static esp_err_t events_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "Cliente SSE conectado");
    
    // Configurar headers para SSE
    httpd_resp_set_type(req, "text/event-stream");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    httpd_resp_set_hdr(req, "Connection", "keep-alive");
    
    char json[300];
    char event[350];
    
    // Enviar dados continuamente
    while (1) {
        // Criar JSON com estado das I/O, contador de produção e estado da máquina
        snprintf(json, sizeof(json),
            "{\"in1\":%d,\"in2\":%d,\"in3\":%d,\"in4\":%d,"
            "\"in5\":%d,\"in6\":%d,\"in7\":%d,\"in8\":%d,"
            "\"do1\":%d,\"do2\":%d,\"do3\":%d,\"do4\":%d,"
            "\"do5\":%d,\"do6\":%d,\"do7\":%d,\"do8\":%d,"
            "\"unidades\":%lu,\"estado\":\"%s\"}",
            gpio_get_level(IN1_botao_start), gpio_get_level(IN2_chave_nivel_baixo), gpio_get_level(IN3_chave_nivel_alto), gpio_get_level(IN4_chave_aux),
            gpio_get_level(IN5), gpio_get_level(IN6), gpio_get_level(IN7), gpio_get_level(IN8),
            do1_state, do2_state, do3_state, do4_state,
            do5_state, do6_state, do7_state, do8_state,
            unidades_produzidas,
            get_estado_nome()
        );
        
        // Formatar como SSE
        snprintf(event, sizeof(event), "data: %s\n\n", json);
        
        // Enviar evento
        if (httpd_resp_send_chunk(req, event, strlen(event)) != ESP_OK) {
            ESP_LOGI(TAG, "Cliente SSE desconectado");
            break;
        }
        
        vTaskDelay(pdMS_TO_TICKS(100)); // Atualizar a cada 100ms
    }
    
    // Finalizar conexão
    httpd_resp_send_chunk(req, NULL, 0);
    return ESP_OK;
}

// Handler para resetar contador
static esp_err_t reset_handler(httpd_req_t *req)
{
    unidades_produzidas = 0;
    ESP_LOGI(TAG, "Contador de produção zerado");
    
    httpd_resp_set_status(req, "303 See Other");
    httpd_resp_set_hdr(req, "Location", "/");
    httpd_resp_send(req, NULL, 0);
    return ESP_OK;
}

// Handler antigo renomeado (não usado mais)
static esp_err_t root_handler(httpd_req_t *req)
{
    // Redirecionar para dashboard
    return dashboard_handler(req);
}

// Handler para atualizar parâmetros
static esp_err_t set_handler(httpd_req_t *req)
{
    char buf[200];

    // Obter parâmetros da URL
    if (httpd_req_get_url_query_str(req, buf, sizeof(buf)) == ESP_OK) {
        char param[32];
        
        // Atualizar T1 (somente se o campo foi preenchido)
        if (httpd_query_key_value(buf, "t1", param, sizeof(param)) == ESP_OK && strlen(param) > 0) {
            T1 = atoi(param);
            ESP_LOGI(TAG, "T1 atualizado para: %d", T1);
        }
        
        // Atualizar Tempo de Prensa (somente se o campo foi preenchido)
        if (httpd_query_key_value(buf, "prensa", param, sizeof(param)) == ESP_OK && strlen(param) > 0) {
            tempo_prensa = atof(param);
            ESP_LOGI(TAG, "Tempo de prensa atualizado para: %.2f", tempo_prensa);
        }
        
        // Atualizar Tempo de Expulsão (somente se o campo foi preenchido)
        if (httpd_query_key_value(buf, "expulsao", param, sizeof(param)) == ESP_OK && strlen(param) > 0) {
            tempo_expulsao = atof(param);
            ESP_LOGI(TAG, "Tempo de expulsão atualizado para: %.2f", tempo_expulsao);
        }
        
        // Atualizar Atraso de Abertura (somente se o campo foi preenchido)
        if (httpd_query_key_value(buf, "atraso", param, sizeof(param)) == ESP_OK && strlen(param) > 0) {
            atraso_abertura = atof(param);
            ESP_LOGI(TAG, "Atraso de abertura atualizado para: %.2f", atraso_abertura);
        }
        
        // Atualizar Tempo de Refrigeração (somente se o campo foi preenchido)
        if (httpd_query_key_value(buf, "refrigeracao", param, sizeof(param)) == ESP_OK && strlen(param) > 0) {
            tempo_refrigeracao = atof(param);
            ESP_LOGI(TAG, "Tempo de refrigeração atualizado para: %.2f", tempo_refrigeracao);
        }
        
        // Atualizar Refrigeração Habilitada
        if (httpd_query_key_value(buf, "refrig_hab", param, sizeof(param)) == ESP_OK) {
            refrigeracao_habilitada = (atoi(param) != 0);
            ESP_LOGI(TAG, "Refrigeração habilitada: %s", refrigeracao_habilitada ? "Sim" : "Não");
        }
        
        // Salvar parâmetros na NVS
        salvar_parametros_nvs();
        
        // NOTA: Se algum timer estiver rodando com esses valores, 
        // será necessário reiniciá-lo manualmente chamando start_timerX(novo_valor)
    }

    // Redirecionar para página de parâmetros
    httpd_resp_set_status(req, "303 See Other");
    httpd_resp_set_hdr(req, "Location", "/parametros");
    httpd_resp_send(req, NULL, 0);
    return ESP_OK;
}

// Iniciar servidor HTTP
static httpd_handle_t start_webserver(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;

    ESP_LOGI(TAG, "Iniciando servidor HTTP na porta %d", config.server_port);
    if (httpd_start(&server, &config) == ESP_OK) {
        ESP_LOGI(TAG, "Servidor HTTP criado com sucesso");
        
        // Registrar handlers
        httpd_uri_t root = {
            .uri       = "/",
            .method    = HTTP_GET,
            .handler   = root_handler,
            .user_ctx  = NULL
        };
        esp_err_t ret = httpd_register_uri_handler(server, &root);
        ESP_LOGI(TAG, "Handler / registrado: %s", ret == ESP_OK ? "OK" : "ERRO");

        httpd_uri_t parametros = {
            .uri       = "/parametros",
            .method    = HTTP_GET,
            .handler   = parametros_handler,
            .user_ctx  = NULL
        };
        ret = httpd_register_uri_handler(server, &parametros);
        ESP_LOGI(TAG, "Handler /parametros registrado: %s", ret == ESP_OK ? "OK" : "ERRO");

        httpd_uri_t monitor = {
            .uri       = "/monitorar",
            .method    = HTTP_GET,
            .handler   = monitor_handler,
            .user_ctx  = NULL
        };
        ret = httpd_register_uri_handler(server, &monitor);
        ESP_LOGI(TAG, "Handler /monitorar registrado: %s", ret == ESP_OK ? "OK" : "ERRO");

        httpd_uri_t events = {
            .uri       = "/events",
            .method    = HTTP_GET,
            .handler   = events_handler,
            .user_ctx  = NULL
        };
        ret = httpd_register_uri_handler(server, &events);
        ESP_LOGI(TAG, "Handler /events registrado: %s", ret == ESP_OK ? "OK" : "ERRO");

        httpd_uri_t set = {
            .uri       = "/set",
            .method    = HTTP_GET,
            .handler   = set_handler,
            .user_ctx  = NULL
        };
        ret = httpd_register_uri_handler(server, &set);
        ESP_LOGI(TAG, "Handler /set registrado: %s", ret == ESP_OK ? "OK" : "ERRO");

        httpd_uri_t reset = {
            .uri       = "/reset",
            .method    = HTTP_GET,
            .handler   = reset_handler,
            .user_ctx  = NULL
        };
        ret = httpd_register_uri_handler(server, &reset);
        ESP_LOGI(TAG, "Handler /reset registrado: %s", ret == ESP_OK ? "OK" : "ERRO");

        ESP_LOGI(TAG, "Servidor HTTP pronto. Acesse http://192.168.4.1");
        
        return server;
    }

    ESP_LOGE(TAG, "Erro ao iniciar servidor HTTP");
    return NULL;
}

void app_main(void)
{
    // Inicializar Wi-Fi como Access Point
    wifi_init_softap();

    // Carregar parâmetros salvos da NVS
    carregar_parametros_nvs();

    // Iniciar servidor web
    start_webserver();

    // Configurar entradas
    gpio_reset_pin(IN1_botao_start);
    gpio_reset_pin(IN2_chave_nivel_baixo);
    gpio_reset_pin(IN3_chave_nivel_alto);
    gpio_reset_pin(IN4_chave_aux);
    gpio_reset_pin(IN7);
    gpio_reset_pin(IN8);
    
    gpio_set_direction(IN1_botao_start, GPIO_MODE_INPUT);
    gpio_set_direction(IN2_chave_nivel_baixo, GPIO_MODE_INPUT);
    gpio_set_direction(IN3_chave_nivel_alto, GPIO_MODE_INPUT);
    gpio_set_direction(IN4_chave_aux, GPIO_MODE_INPUT);
    gpio_set_direction(IN7, GPIO_MODE_INPUT);
    gpio_set_direction(IN8, GPIO_MODE_INPUT);
    
    // IN5 (GPIO36) e IN6 (GPIO39) são somente input - não precisam de configuração adicional
    gpio_set_direction(IN5, GPIO_MODE_INPUT);
    gpio_set_direction(IN6, GPIO_MODE_INPUT);

    // Configurar saídas
    gpio_reset_pin(DO1_motor_braco);
    gpio_reset_pin(DO2_motor_esteira);
    gpio_reset_pin(DO3_bomba_refri);
    gpio_reset_pin(DO4_aquecedor);
    gpio_reset_pin(DO5);
    gpio_reset_pin(DO6);
    gpio_reset_pin(DO7);
    gpio_reset_pin(DO8);
    
    gpio_set_direction(DO1_motor_braco, GPIO_MODE_OUTPUT);
    gpio_set_direction(DO2_motor_esteira, GPIO_MODE_OUTPUT);
    gpio_set_direction(DO3_bomba_refri, GPIO_MODE_OUTPUT);
    gpio_set_direction(DO4_aquecedor, GPIO_MODE_OUTPUT);
    gpio_set_direction(DO5, GPIO_MODE_OUTPUT);
    gpio_set_direction(DO6, GPIO_MODE_OUTPUT);
    gpio_set_direction(DO7, GPIO_MODE_OUTPUT);
    gpio_set_direction(DO8, GPIO_MODE_OUTPUT);

    // Configurar interrupções para IN1 a IN4
    gpio_set_intr_type(IN1_botao_start, GPIO_INTR_NEGEDGE); // Interrupção na borda de descida
    gpio_set_intr_type(IN2_chave_nivel_baixo, GPIO_INTR_NEGEDGE);
    gpio_set_intr_type(IN3_chave_nivel_alto, GPIO_INTR_NEGEDGE);
    gpio_set_intr_type(IN4_chave_aux, GPIO_INTR_NEGEDGE);

    // Instalar serviço de ISR
    gpio_install_isr_service(0);

    // Anexar handlers de interrupção
    gpio_isr_handler_add(IN1_botao_start, in1_isr_handler, NULL);
    gpio_isr_handler_add(IN2_chave_nivel_baixo, in2_isr_handler, NULL);
    gpio_isr_handler_add(IN3_chave_nivel_alto, in3_isr_handler, NULL);
    gpio_isr_handler_add(IN4_chave_aux, in4_isr_handler, NULL);

    // Configurar Timer 1
    esp_timer_create_args_t timer1_args = {
        .callback = &timer1_callback,
        .name = "timer1"
    };
    esp_timer_create(&timer1_args, &timer1_handle);

    // Configurar Timer 2
    esp_timer_create_args_t timer2_args = {
        .callback = &timer2_callback,
        .name = "timer2"
    };
    esp_timer_create(&timer2_args, &timer2_handle);

    // Configurar Timer 3
    esp_timer_create_args_t timer3_args = {
        .callback = &timer3_callback,
        .name = "timer3"
    };
    esp_timer_create(&timer3_args, &timer3_handle);

    ESP_LOGI(TAG, "Timers criados (parados). Use start_timer1/2/3() para iniciar");

    while(1) {
        stateMachine();
        // Se IN1 = true então DO1 = 1
        /*do1_state = gpio_get_level(IN1);
        do2_state = gpio_get_level(IN2);
        do3_state = gpio_get_level(IN3);
        do4_state = gpio_get_level(IN4);
        do5_state = gpio_get_level(IN5);
        do6_state = gpio_get_level(IN6);
        do7_state = gpio_get_level(IN7);
        do8_state = gpio_get_level(IN8);
        
        gpio_set_level(DO1, do1_state);
        gpio_set_level(DO2, do2_state);
        gpio_set_level(DO3, do3_state);
        gpio_set_level(DO4, do4_state);
        gpio_set_level(DO5, do5_state);
        gpio_set_level(DO6, do6_state);
        gpio_set_level(DO7, do7_state);
        gpio_set_level(DO8, do8_state);*/

        vTaskDelay(pdMS_TO_TICKS(10)); // Delay de 10ms
    }
}
