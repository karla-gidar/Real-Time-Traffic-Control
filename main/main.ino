#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <freertos/timers.h>
#include <ESP32Servo.h>

// *** Configurare pini ***
#define TRIG_PIN_IN 25       // Pinul pentru trigger-ul senzorului de proximitate de intrare
#define ECHO_PIN_IN 26       // Pinul pentru echo-ul senzorului de proximitate de intrare
#define TRIG_PIN_OUT 32      // Pinul pentru trigger-ul senzorului de proximitate de ieșire
#define ECHO_PIN_OUT 33      // Pinul pentru echo-ul senzorului de proximitate de ieșire
#define SERVO_PIN 14         // Pinul pentru servo (bariera)

#define GREEN_LIGHT_PIN 12   // LED verde (semafor verde)
#define YELLOW_LIGHT_PIN 4   // LED galben (semafor galben)
#define RED_LIGHT_PIN 13     // LED roșu (semafor roșu)
#define LED_PIN 23           // LED pentru alertă gaz
#define SENSOR_PIN 34        // Pin pentru senzorul de gaz
#define THRESHOLD 4000       // Pragul pentru detectarea gazului

#define LED_PAIR_1 22        // Primul LED din tunel
#define LED_PAIR_2 21        // Al doilea LED din tunel
#define LED_PAIR_3 19        // Al treilea LED din tunel
#define LED_PAIR_4 18        // Al patrulea LED din tunel
#define LED_PAIR_5 5       // Al cincilea LED din tunel

Servo barrierServo;        // Obiect pentru controlul barierei

// *** Semafore și Mutex-uri ***
SemaphoreHandle_t xCarDetectedSemaphore;  // Semafor pentru detectarea mașinilor la intrare
SemaphoreHandle_t xCarExitedSemaphore;    // Semafor pentru detectarea mașinilor la ieșire
SemaphoreHandle_t xSerialMutex;           // Mutex pentru accesul la Serial Monitor
SemaphoreHandle_t xCarsMutex;             // Mutex pentru protejarea numărului de mașini din tunel

// *** Timere pentru control ***
TimerHandle_t xGasTimer;           // Timer pentru alertă gaz
TimerHandle_t xTunnelLightTimer;   // Timer pentru controlul LED-urilor tunelului

// *** Variabile globale ***
bool carDetected = false;   // Starea detectării unei mașini la intrare
int carsInTunnel = 0;       // Numărul de mașini aflate în tunel
bool gasDetected = false;   // Starea detectării gazului

// *** Funcție pentru măsurarea distanței folosind senzorii de proximitate ***
float measureDistance(int trigPin, int echoPin) {
    digitalWrite(trigPin, LOW);
    delayMicroseconds(2);
    digitalWrite(trigPin, HIGH);
    delayMicroseconds(10);
    digitalWrite(trigPin, LOW);

    long duration = pulseIn(echoPin, HIGH, 10000); // Măsurarea duratei semnalului
    return (duration > 0) ? (duration * 0.0343) / 2 : -1; // Conversia în centimetri
}

// *** Callback pentru Timer-ul de alertă gaz ***
void gasTimerCallback(TimerHandle_t xTimer) {
    gasDetected = false;               // Resetarea stării gazului
    digitalWrite(LED_PIN, LOW);        // Stingerea LED-ului de alertă gaz
    Serial.println("Gazul a dispărut, acces permis.");
}

// *** Callback pentru Timer-ul de LED-uri tunel ***
void tunnelLightTimerCallback(TimerHandle_t xTimer) {
    static bool lastTunnelLightState = false;

    if (carsInTunnel > 0 && !lastTunnelLightState) {
        // Aprindere progresivă a LED-urilor
        Serial.println("Aprindere LED-uri tunel:");
        digitalWrite(LED_PAIR_1, HIGH); vTaskDelay(pdMS_TO_TICKS(500));
        digitalWrite(LED_PAIR_2, HIGH); vTaskDelay(pdMS_TO_TICKS(500));
        digitalWrite(LED_PAIR_3, HIGH); vTaskDelay(pdMS_TO_TICKS(500));
        digitalWrite(LED_PAIR_4, HIGH); vTaskDelay(pdMS_TO_TICKS(500));
        digitalWrite(LED_PAIR_5, HIGH);
        lastTunnelLightState = true;
    } else {
        // Stingere progresivă a LED-urilor
        Serial.println("Stingere LED-uri tunel:");
        digitalWrite(LED_PAIR_1, LOW); vTaskDelay(pdMS_TO_TICKS(500));
        digitalWrite(LED_PAIR_2, LOW); vTaskDelay(pdMS_TO_TICKS(500));
        digitalWrite(LED_PAIR_3, LOW); vTaskDelay(pdMS_TO_TICKS(500));
        digitalWrite(LED_PAIR_4, LOW); vTaskDelay(pdMS_TO_TICKS(500));
        digitalWrite(LED_PAIR_5, LOW);
        lastTunnelLightState = false;
    }
}
        Serial.println("Stingere LED-uri tunel:");
        digitalWrite(LED_PAIR_1, LOW); vTaskDelay(pdMS_TO_TICKS(500));
        digitalWrite(LED_PAIR_2, LOW); vTaskDelay(pdMS_TO_TICKS(500));
        digitalWrite(LED_PAIR_3, LOW); vTaskDelay(pdMS_TO_TICKS(500));
        digitalWrite(LED_PAIR_4, LOW); vTaskDelay(pdMS_TO_TICKS(500));
        digitalWrite(LED_PAIR_5, LOW);
        lastTunnelLightState = false;
    }
}

// *** Task detectare gaz ***
void gasDetectionTask(void *pvParameters) {
    while (1) {
        int sensorValue = analogRead(SENSOR_PIN); // Citirea valorii de la senzorul de gaz

        if (sensorValue > THRESHOLD) {
            gasDetected = true; // Setarea alertei de gaz
            digitalWrite(LED_PIN, HIGH); // Aprinderea LED-ului de alertă gaz
            xTimerStart(xGasTimer, 0);   // Pornirea timer-ului pentru resetarea alertei

            // Acces exclusiv la Serial Monitor
            xSemaphoreTake(xSerialMutex, portMAX_DELAY);
            Serial.print("ALERTĂ GAZ! Valoare: ");
            Serial.println(sensorValue);
            Serial.println("ACCES BLOCAT!");
            xSemaphoreGive(xSerialMutex);
        }

        vTaskDelay(pdMS_TO_TICKS(1000)); // Timp de așteptare între citiri
    }
}

// *** Task detectare intrare mașină ***
void carEntryDetectionTask(void *pvParameters) {
    while (1) {
        float distance = measureDistance(TRIG_PIN_IN, ECHO_PIN_IN); // Măsurarea distanței la intrare

        if (distance > 0 && distance < 5 && !carDetected) {
            if (gasDetected) {
                // Blocare acces dacă gazul este detectat
                Serial.println("ACCES BLOCAT! GAZ DETECTAT!");
            } else if (carsInTunnel >= 5) {
                // Blocare acces dacă tunelul este plin
                Serial.println("TRAFIC MARE! ACCES INTERZIS!");
            } else {
                // Detectarea unei mașini la intrare
                carDetected = true;
                Serial.println("Mașină detectată la intrare!");
                xSemaphoreGive(xCarDetectedSemaphore); // Semnalizare pentru TrafficControlTask
            }
        }

        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
// *** Task detectare ieșire mașină ***
void carExitDetectionTask(void *pvParameters) {
    while (1) {
        float distance = measureDistance(TRIG_PIN_OUT, ECHO_PIN_OUT); // Măsurarea distanței la ieșire

        if (distance > 0 && distance < 5) {
            vTaskDelay(pdMS_TO_TICKS(2000)); // Așteptare pentru confirmarea ieșirii
            carsInTunnel = max(0, carsInTunnel - 1); // Decrementarea numărului de mașini
            Serial.print("Mașină a ieșit din tunel! Număr actual: ");
            Serial.println(carsInTunnel);
            xSemaphoreGive(xCarExitedSemaphore); // Semnalizarea ieșirii
        }

        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

// *** Task control trafic ***
void trafficControlTask(void *pvParameters) {
    digitalWrite(RED_LIGHT_PIN, HIGH); // Inițial, semaforul este roșu
    barrierServo.write(30);            // Bariera este închisă

    while (1) {
        if (!gasDetected) {
            if (xSemaphoreTake(xCarDetectedSemaphore, portMAX_DELAY)) {
                // Deschiderea barierei pentru o mașină
                digitalWrite(RED_LIGHT_PIN, LOW);
                digitalWrite(YELLOW_LIGHT_PIN, HIGH);
                vTaskDelay(pdMS_TO_TICKS(1000));
                digitalWrite(YELLOW_LIGHT_PIN, LOW);
                digitalWrite(GREEN_LIGHT_PIN, HIGH);
                barrierServo.write(120);
                vTaskDelay(pdMS_TO_TICKS(2000));

                // Incrementarea numărului de mașini în tunel
                xSemaphoreTake(xCarsMutex, portMAX_DELAY);
                carsInTunnel++;
                Serial.print("Mașină a intrat în tunel! Număr actual: ");
                Serial.println(carsInTunnel);
                xSemaphoreGive(xCarsMutex);

                // Resetare semafor și barieră
                digitalWrite(GREEN_LIGHT_PIN, LOW);
                digitalWrite(RED_LIGHT_PIN, HIGH);
                barrierServo.write(30);
                carDetected = false;
            }
        }

        if (carsInTunnel == 0) {
            xTimerStop(xTunnelLightTimer, 0); // Oprirea LED-urilor tunelului dacă nu e nicio mașină
        }

        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
void setup() {
    Serial.begin(115200);

    Serial.println("\n\n SISTEM PORNIT! \n");

    // Configurare pini
    pinMode(TRIG_PIN_IN, OUTPUT);
    pinMode(ECHO_PIN_IN, INPUT);
    pinMode(TRIG_PIN_OUT, OUTPUT);
    pinMode(ECHO_PIN_OUT, INPUT);
    pinMode(GREEN_LIGHT_PIN, OUTPUT);
    pinMode(YELLOW_LIGHT_PIN, OUTPUT);
    pinMode(RED_LIGHT_PIN, OUTPUT);
    pinMode(SENSOR_PIN, INPUT);
    pinMode(LED_PIN, OUTPUT);
    pinMode(LED_PAIR_1, OUTPUT);
    pinMode(LED_PAIR_2, OUTPUT);
    pinMode(LED_PAIR_3, OUTPUT);
    pinMode(LED_PAIR_4, OUTPUT);
    pinMode(LED_PAIR_5, OUTPUT);

    barrierServo.attach(SERVO_PIN);  // Atașarea servo-motorului
    barrierServo.write(30);          // Bariera este închisă inițial

    // Creare semafoare și mutex-uri
    xSerialMutex = xSemaphoreCreateMutex();
    xCarsMutex = xSemaphoreCreateMutex();
    xCarDetectedSemaphore = xSemaphoreCreateBinary();
    xCarExitedSemaphore = xSemaphoreCreateBinary();

    // Creare timere
    xGasTimer = xTimerCreate("GasTimer", pdMS_TO_TICKS(5000), pdFALSE, NULL, gasTimerCallback);
    xTunnelLightTimer = xTimerCreate("TunnelLightTimer", pdMS_TO_TICKS(500), pdTRUE, NULL, tunnelLightTimerCallback);

    // Creare task-uri
    xTaskCreate(carEntryDetectionTask, "CarEntry", 8192, NULL, 2, NULL);
    xTaskCreate(carExitDetectionTask, "CarExit", 8192, NULL, 2, NULL);
    xTaskCreate(trafficControlTask, "TrafficControl", 8192, NULL, 3, NULL);
    xTaskCreate(gasDetectionTask, "GasDetection", 8192, NULL, 4, NULL);
}

void loop() {
}
