#define BLYNK_PRINT Serial

#define BLYNK_TEMPLATE_ID
#define BLYNK_TEMPLATE_NAME
#define BLYNK_AUTH_TOKEN

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <PZEM004Tv30.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

char ssid[] = ;
char pass[] = ;

#define RELAY_PIN 5

// 1. PZEM004T (Ana Hat)
#define PZEM_RX_PIN 26
#define PZEM_TX_PIN 25

// 2. PZEM004T (Kaçak Akım için)
#define PZEM2_RX_PIN 16
#define PZEM2_TX_PIN 17

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

PZEM004Tv30 pzem(Serial2, PZEM_RX_PIN, PZEM_TX_PIN);
PZEM004Tv30 pzem2(Serial1, PZEM2_RX_PIN, PZEM2_TX_PIN);

SemaphoreHandle_t dataMutex;
SemaphoreHandle_t i2cMutex; 
TaskHandle_t TaskControl;
TaskHandle_t TaskComm;

// Limitler
float max_power = 5000.0;
float max_current = 20.0;
float min_volt = 180.0;
float max_volt = 250.0;
float max_leakage = 30.0; 

// Anlık Sensör Verileri
float current_voltage = 0.0;
float current_current = 0.0;
float current_power = 0.0;
float current_leakage = 0.0;

// Ortalama Hesaplama Değişkenleri
float sum_voltage = 0.0;
float sum_current = 0.0;
float sum_power = 0.0;
float sum_leakage = 0.0;
int sample_count_pzem1 = 0;
int sample_count_pzem2 = 0;

// Durum Değişkenleri
int relay_state = 0;
bool voltage_error_flag = false;
unsigned long voltage_normal_start_time = 0;

// Anomali Tespiti Değişkenleri
bool anomaly_detection_enabled = false;
float ema_current = 0.0;
float ema_power = 0.0;
const float anomaly_alpha = 0.1; // Öğrenme katsayısı

// OLED Limit Gösterim Değişkenleri
bool show_limits_flag = false;
unsigned long limit_display_timer = 0;

// Çekirdekler Arası İletişim Bayrakları ve Verileri
bool send_alert_flag = false;
bool send_recover_flag = false;
String alert_reason = "";

BLYNK_WRITE(V0) {
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  relay_state = param.asInt();
  digitalWrite(RELAY_PIN, relay_state == 1 ? LOW : HIGH);
  
  if (relay_state == 1) {
      voltage_error_flag = false;
      voltage_normal_start_time = 0;
  }
  xSemaphoreGive(dataMutex);
}

BLYNK_WRITE(V4) { 
  xSemaphoreTake(dataMutex, portMAX_DELAY); 
  max_power = param.asFloat(); 
  show_limits_flag = true; 
  limit_display_timer = millis(); 
  xSemaphoreGive(dataMutex); 
}

BLYNK_WRITE(V5) { 
  xSemaphoreTake(dataMutex, portMAX_DELAY); 
  max_current = param.asFloat(); 
  show_limits_flag = true; 
  limit_display_timer = millis(); 
  xSemaphoreGive(dataMutex); 
}

BLYNK_WRITE(V6) { 
  xSemaphoreTake(dataMutex, portMAX_DELAY); 
  min_volt = param.asFloat(); 
  show_limits_flag = true; 
  limit_display_timer = millis(); 
  xSemaphoreGive(dataMutex); 
}

BLYNK_WRITE(V7) { 
  xSemaphoreTake(dataMutex, portMAX_DELAY); 
  max_volt = param.asFloat(); 
  show_limits_flag = true; 
  limit_display_timer = millis(); 
  xSemaphoreGive(dataMutex); 
}

BLYNK_WRITE(V8) { 
  xSemaphoreTake(dataMutex, portMAX_DELAY); 
  max_leakage = param.asFloat(); 
  show_limits_flag = true; 
  limit_display_timer = millis(); 
  xSemaphoreGive(dataMutex); 
}

// Anomali Tespiti Modu (Aç/Kapat)
BLYNK_WRITE(V13) {
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  anomaly_detection_enabled = (param.asInt() == 1);
  if (!anomaly_detection_enabled) {
      ema_current = 0.0;
      ema_power = 0.0;
  }
  xSemaphoreGive(dataMutex);
}

void updateOLED() {
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  int r_state = relay_state;
  bool v_err = voltage_error_flag;
  unsigned long v_time = voltage_normal_start_time;
  float c_leak = current_leakage;
  float c_volt = current_voltage;
  float c_curr = current_current;
  bool anomaly_state = anomaly_detection_enabled;
  
  bool show_lim = show_limits_flag;
  unsigned long lim_timer = limit_display_timer;
  float m_pow = max_power;
  float m_curr = max_current;
  float m_v_min = min_volt;
  float m_v_max = max_volt;
  float m_leak = max_leakage;
  xSemaphoreGive(dataMutex);

  if (show_lim && (millis() - lim_timer >= 3000)) {
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    show_limits_flag = false;
    show_lim = false;
    xSemaphoreGive(dataMutex);
  }

  // WiFi durumunun kontrolü
  bool wifi_connected = (WiFi.status() == WL_CONNECTED);

  xSemaphoreTake(i2cMutex, portMAX_DELAY);
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  
  if (show_lim) {
    display.setCursor(0, 0);
    display.println("--- YENI SINIRLAR ---");
    
    display.setCursor(0, 16);
    display.print("V: ");
    display.print(m_v_min, 1);
    display.print("-");
    display.print(m_v_max, 1);
    
    display.setCursor(0, 32);
    display.print("I Max: ");
    display.print(m_curr, 1);
    display.print(" A");
    
    display.setCursor(0, 48);
    display.print("P:");
    display.print(m_pow, 0);
    display.print("W L:");
    display.print(m_leak, 1);
    display.println("mA");
  } else {
    display.setCursor(0, 0);
    display.print("V: "); 
    display.print(c_volt, 1); 
    display.print("V  I: "); 
    display.print(c_curr, 2); 
    display.println("A");

    display.setCursor(0, 16);
    display.print("Kacak: ");
    display.print(isnan(c_leak) ? 0.0 : c_leak, 2);
    display.println(" mA");

    display.setCursor(0, 32);
    display.print("Role: ");
    display.print((r_state == 1) ? "AKTIF" : "PASIF");
    if (anomaly_state) display.print(" [A]");
    
    // Ana ekrana WiFi durumu yazdırma
    if (wifi_connected) {
      display.print(" W:OK");
    } else {
      display.print(" W:YOK");
    }
    display.println();

    if (v_err) {
      display.setCursor(0, 48);
      int kalan_sure = 60 - ((millis() - v_time) / 1000);
      if (v_time > 0 && kalan_sure > 0) {
        display.print("Bekleniyor: ");
        display.print(kalan_sure);
        display.println("s");
      } else {
        display.println("Voltaj Hatasi");
      }
    }
  }
  
  display.display();
  xSemaphoreGive(i2cMutex);
}

// CORE 1: Hızlı Kontrol Görevi
void controlTask(void * pvParameters) {
  for(;;) {
    float v = pzem.voltage();
    float i = pzem.current();
    float p = pzem.power();
    float leak_i = pzem2.current();

    xSemaphoreTake(dataMutex, portMAX_DELAY);
    current_voltage = v;
    current_current = i;
    current_power = p;
    bool local_anomaly_enabled = anomaly_detection_enabled;
    
    if (!isnan(leak_i)) {
      current_leakage = leak_i * 1000.0;
    } else {
      current_leakage = NAN;
    }

    if (!isnan(v) && !isnan(i) && !isnan(p)) {
      bool v_out_of_bounds = (v < min_volt || v > max_volt);
      bool i_out_of_bounds = (i > max_current);
      bool p_out_of_bounds = (p > max_power);
      bool leak_out_of_bounds = (!isnan(current_leakage) && current_leakage > max_leakage);
      bool anomaly_detected = false;

      // Anomali Tespiti Mantığı
      if (local_anomaly_enabled && relay_state == 1) {
        if (ema_current == 0.0) {
            ema_current = i;
            ema_power = p;
        } else {
            // Değerleri öğren ve güncelle
            ema_current = (anomaly_alpha * i) + ((1.0 - anomaly_alpha) * ema_current);
            ema_power = (anomaly_alpha * p) + ((1.0 - anomaly_alpha) * ema_power);

            // Beklenen normal davranıştan %50'den fazla ani sapma kontrolü
            if ((abs(i - ema_current) > (ema_current * 0.5)) && ema_current > 1.0) {
                anomaly_detected = true;
            }
        }
      }

      if (v_out_of_bounds || i_out_of_bounds || p_out_of_bounds || leak_out_of_bounds || anomaly_detected) {
        if (relay_state == 1) {
          relay_state = 0;
          digitalWrite(RELAY_PIN, HIGH); 
          send_alert_flag = true; 
          
          if (anomaly_detected) {
            alert_reason = "Anomali Tespiti (Guc/Akim Sapmasi)";
          } else if (leak_out_of_bounds) {
            alert_reason = "Kacak Akim (" + String(current_leakage, 1) + " mA)";
          } else if (v_out_of_bounds) {
            alert_reason = "Voltaj (" + String(v, 1) + " V)";
          } else if (i_out_of_bounds) {
            alert_reason = "Akim (" + String(i, 2) + " A)";
          } else if (p_out_of_bounds) {
            alert_reason = "Guc (" + String(p, 0) + " W)";
          }
        }

        if (v_out_of_bounds) {
          voltage_error_flag = true;
          voltage_normal_start_time = 0;
        }
      } else {
        if (voltage_error_flag) {
          if (voltage_normal_start_time == 0) {
            voltage_normal_start_time = millis();
          } else if (millis() - voltage_normal_start_time >= 60000UL) {
            relay_state = 1;
            digitalWrite(RELAY_PIN, LOW);
            voltage_error_flag = false;
            voltage_normal_start_time = 0;
            send_recover_flag = true;
          }
        }
      }
    }
    xSemaphoreGive(dataMutex);

    vTaskDelay(pdMS_TO_TICKS(200)); 
  }
}

// CORE 0: İletişim Görevi
void commTask(void * pvParameters) {
  unsigned long last_accum_time = 0;
  unsigned long last_send_time = 0;
  unsigned long last_oled_time = 0;

  for(;;) {
    Blynk.run();
    unsigned long current_time = millis();

    if (current_time - last_accum_time >= 1000) {
      last_accum_time = current_time;
      
      xSemaphoreTake(dataMutex, portMAX_DELAY);
      if (!isnan(current_voltage) && !isnan(current_current) && !isnan(current_power)) {
        sum_voltage += current_voltage;
        sum_current += current_current;
        sum_power += current_power;
        sample_count_pzem1++;
      }
      if (!isnan(current_leakage)) {
        sum_leakage += current_leakage;
        sample_count_pzem2++;
      }
      xSemaphoreGive(dataMutex);
    }

    if (current_time - last_send_time >= 10000UL) {
      last_send_time = current_time;
      
      if (sample_count_pzem1 > 0) {
        float avg_v = sum_voltage / sample_count_pzem1;
        float avg_i = sum_current / sample_count_pzem1;
        float avg_p = sum_power / sample_count_pzem1;

        Blynk.virtualWrite(V1, avg_v);
        Blynk.virtualWrite(V2, avg_i);
        Blynk.virtualWrite(V3, avg_p);

        sum_voltage = 0.0;
        sum_current = 0.0;
        sum_power = 0.0;
        sample_count_pzem1 = 0;
      }
      
      if (sample_count_pzem2 > 0) {
        float avg_leak = sum_leakage / sample_count_pzem2;
        Blynk.virtualWrite(V11, avg_leak); 

        sum_leakage = 0.0;
        sample_count_pzem2 = 0;
      }
      
      xSemaphoreTake(dataMutex, portMAX_DELAY);
      int r_state = relay_state;
      xSemaphoreGive(dataMutex);
      Blynk.virtualWrite(V12, r_state); 
    }

    String local_alert_reason = "";
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    bool alert = send_alert_flag;
    bool recover = send_recover_flag;
    float alert_current = current_current;
    float alert_power = current_power;
    if (alert) {
      send_alert_flag = false;
      local_alert_reason = alert_reason;
    }
    if (recover) send_recover_flag = false;
    xSemaphoreGive(dataMutex);

    if (alert) {
      Blynk.virtualWrite(V0, 0);
      Blynk.virtualWrite(V9, alert_current);
      Blynk.virtualWrite(V10, alert_power);
      
      String alert_msg = String("Sistem kapatildi! Asilan limit: ") + local_alert_reason;
      Serial.println(alert_msg);
      Blynk.logEvent("koruma_uyarisi", alert_msg);
    }
    
    if (recover) {
      Blynk.virtualWrite(V0, 1);
      Serial.println("KORUMA KALKTI: Voltaj normale dondu.");
      Blynk.logEvent("sistem_kurtarma", "Voltaj seviyesi normale dondu. Role tekrar aktif edildi.");
    }

    if (current_time - last_oled_time >= 1000) {
      last_oled_time = current_time;
      updateOLED();
    }

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

BLYNK_CONNECTED() {
  Blynk.syncVirtual(V0, V4, V5, V6, V7, V8); 
}

void setup() {
  Serial.begin(115200);

  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, HIGH); 
  
  Wire.begin();
  
  dataMutex = xSemaphoreCreateMutex();
  i2cMutex = xSemaphoreCreateMutex();

  xSemaphoreTake(i2cMutex, portMAX_DELAY);
  
  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("HATA: OLED baglantisi basarisiz"));
  } else {
    display.clearDisplay();
    display.display(); // Ekran başlangıçta boş kalacak
  }
  xSemaphoreGive(i2cMutex);

  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);

  xTaskCreatePinnedToCore(controlTask, "ControlTask", 4096, NULL, 1, &TaskControl, 1);
  xTaskCreatePinnedToCore(commTask, "CommTask", 8192, NULL, 1, &TaskComm, 0);
}

void loop() {
  vTaskDelete(NULL);
}
