#include <Arduino.h> // ugh,... würde gerne die pico sdk ausprobieren aber das wird wohl einfacher/schneller sein
#include <Wire.h>

#include <SparkFun_BMI270_Arduino_Library.h> // IMU
#include <RTClib.h>

using task_t = void(*)(void);

class task_handler_t
{
private:
    static constexpr uint8_t MAX_TASK_AMOUNT { 10 };
    volatile uint8_t _task_idx = 0;
    uint8_t _task_size = 0;
    task_t _tasks[MAX_TASK_AMOUNT] = {0};

public:
    void add_task(task_t task)
    {
        if (_task_size + 1 > MAX_TASK_AMOUNT) return;

        _task_idx += 1;
        _tasks[_task_idx] = task;
    }

    void execute(void) { _tasks[_task_idx]; };

    void next_task(void)
    {
        _task_idx = (_task_idx + 1) % _task_size;
    };

    void previous_task(void)
    {
        _task_idx = (_task_idx - 1) % _task_size;
    };
}task_handler;

static constexpr uint8_t IMU_ADDR { 0b1101'000 };

BMI270 imu;
RTC_PCF8563 rtc;

uint8_t btn_0 = 24, btn_1 = 25;

void read_imu()
{
    imu.getSensorData();

    // Print acceleration data
    Serial.print("Acceleration in g's");
    Serial.print("\tX: ");
    Serial.print(imu.data.accelX, 3);
    Serial.print("\tY: ");
    Serial.print(imu.data.accelY, 3);
    Serial.print("\tZ: ");
    Serial.print(imu.data.accelZ, 3);

    Serial.print("\t");
    // Print rotation data
    Serial.print("Rotation in deg/sec");
    Serial.print("\tX: ");
    Serial.print(imu.data.gyroX, 3);
    Serial.print("\tY: ");
    Serial.print(imu.data.gyroY, 3);
    Serial.print("\tZ: ");
    Serial.println(imu.data.gyroZ, 3);
}

void read_date()
{
    DateTime now = rtc.now();

    Serial.print(now.year(), DEC);
    Serial.print('/');
    Serial.print(now.month(), DEC);
    Serial.print('/');
    Serial.print(now.day(), DEC);
    Serial.print("--");
    Serial.print(now.hour(), DEC);
    Serial.print(':');
    Serial.print(now.minute(), DEC);
    Serial.print(':');
    Serial.print(now.second(), DEC);
    Serial.println();
}

void setup()
{
    Serial.begin(115200);

    // setup buttons interrupt
    attachInterrupt(digitalPinToInterrupt(btn_0), [](){ task_handler.next_task(); }, FALLING);
    attachInterrupt(digitalPinToInterrupt(btn_0), [](){ task_handler.previous_task(); }, FALLING);

    // setup i2c
    Wire.begin();

    while(imu.beginI2C(IMU_ADDR) != BMI2_OK)
    {
        Serial.println("Error: BMI270 not connected, check wiring and I2C address!");
        delay(1000);
    }

    while (!rtc.begin())
    {
        Serial.println("Error: Couldn't find RTC");
        delay(1000);
    }

      if (rtc.lostPower())
      {
        Serial.println("RTC is NOT initialized, let's set the time!");
        // When time needs to be set on a new device, or after a power loss, the
        // following line sets the RTC to the date & time this sketch was compiled
        rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
        // This line sets the RTC with an explicit date & time, for example to set
        // January 21, 2014 at 3am you would call:
        // rtc.adjust(DateTime(2014, 1, 21, 3, 0, 0));
        //
        // Note: allow 2 seconds after inserting battery or applying external power
        // without battery before calling adjust(). This gives the PCF8523's
        // crystal oscillator time to stabilize. If you call adjust() very quickly
        // after the RTC is powered, lostPower() may still return true.
    }

    // When time needs to be re-set on a previously configured device, the
    // following line sets the RTC to the date & time this sketch was compiled
    // rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    // This line sets the RTC with an explicit date & time, for example to set
    // January 21, 2014 at 3am you would call:
    // rtc.adjust(DateTime(2014, 1, 21, 3, 0, 0));

    // When the RTC was stopped and stays connected to the battery, it has
    // to be restarted by clearing the STOP bit. Let's do this to ensure
    // the RTC is running
    rtc.start();

    // MCU FLASH - do nothing
    task_handler.add_task(read_imu);
    task_handler.add_task(read_date);
}

void loop()
{
    // MCU FLASH - do nothing
    task_handler.execute();
    delay(100);
}
