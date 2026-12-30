#include <Arduino.h> // ugh,... würde gerne die pico sdk ausprobieren aber das wird wohl einfacher/schneller sein
#include <Wire.h>
#include <I2S.h>
#include <lvgl.h>

#define TEST_STATE_MCU_FLASH 1
#define TEST_STATE_BASIC_FUNCTIONAL_TEST 2

#define ACTIVE_TEST_STATE TEST_STATE_BASIC_FUNCTIONAL_TEST

// yay external library slop
#include <SparkFun_BMI270_Arduino_Library.h> // IMU
#include <RTClib.h>
#include <Adafruit_MMC56x3.h> // Magnetometer

////// data structures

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
        if (_task_size > MAX_TASK_AMOUNT) return;

        _tasks[_task_idx] = task;
        _task_idx += 1;
    }

    void execute(void) { _tasks[_task_idx](); };

    void next_task(void)
    {
        if (_task_idx + 1 >= _task_size)
        {
            _task_idx = 0;
        }
        else
        {
            _task_idx += 1;
        }
        // _task_idx = (_task_idx + 1) % _task_size;
    };

    void previous_task(void)
    {
        if (_task_idx - 1 <= 0)
        {
            _task_idx = _task_size - 1;
        }
        else
        {
            _task_idx -= 1;
        }
        // _task_idx = (_task_idx - 1) % _task_size;
    };
}task_handler;

///// global constants + variables/handles


namespace codec { // es8311
    static constexpr uint8_t I2C_SDA { 2 };
    static constexpr uint8_t I2C_SCL { 3 };
    static constexpr uint16_t SAMPLE_RATE { 16'000 };
}

namespace sensors {
    static constexpr uint8_t I2C_SDA { 0 };
    static constexpr uint8_t I2C_SCL { 1 };
}

static constexpr uint8_t I2S_BCLK { 4 };
static constexpr uint8_t I2S_DOUT { 7 };

static constexpr uint8_t CODEC_ADDR { 0x18 };
static constexpr uint8_t IMU_ADDR { 0b1101'000 };

BMI270 imu;
RTC_PCF8563 rtc;
Adafruit_MMC5603 mmc = Adafruit_MMC5603(12345);
I2S i2s(INPUT);

uint8_t btn_0 = 24, btn_1 = 25;

static void lv_log_print_g_cb(lv_log_level_t level, const char *buf)
{
    LV_UNUSED(level);
    Serial.write(buf);
}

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

void read_mmc()
{
    // Get a new sensor event 
    sensors_event_t event;
    mmc.getEvent(&event);

    // Display the results (magnetic vector values are in micro-Tesla (uT))
    Serial.print("X: ");
    Serial.print(event.magnetic.x);
    Serial.print("  Y: ");
    Serial.print(event.magnetic.y);
    Serial.print("  Z: ");
    Serial.print(event.magnetic.z);
    Serial.println("  uT");

    // der hat on-board temperatur sensor btw, lol
    // mmc.readTemperature();
}

void read_mic()
{
    int16_t left = 0;
    int16_t right = 0;

    i2s.read16(&left, &right);

    Serial.print("Mic output: left : ");
    Serial.print(left);
    Serial.print("  right: ");
    Serial.print(right);
    Serial.println();
}

bool writeReg(uint8_t reg, uint8_t value)
{
    Wire1.beginTransmission(CODEC_ADDR);
    Wire1.write(reg);
    Wire1.write(value);
    return Wire1.endTransmission() == 0;
}

bool initCodec()
{
    struct Register {
        uint8_t reg;
        uint8_t value;
    };

    const Register config[] = {
        // =========================================
        // RESET AND OPERATING MODE
        // =========================================

        // Register 0x00:
        // Digital reset, clock manager reset,
        // ADC/DAC digital reset
        {0x00, 0x1F},

        // Register 0x00:
        // Bit 7 = 1: Codec state machine ON
        // Bit 6 = 0: I2S Slave mode
        // Bit 5 = 0: Power-up sequence enabled
        // Bits 4:0 = 0: Resets released
        // {0x00, 0x80},
        {0x00, 0x84},


        // =========================================
        // CLOCK CONFIGURATION
        // =========================================

        // Register 0x01:
        // Bit 7 = 1: Use BCLK instead of MCLK
        // Bit 6 = 0: Normal clock polarity
        // Bit 5 = 0: MCLK input disabled
        // Bit 4 = 1: BCLK clock enabled
        // Bit 3 = 1: ADC digital clock enabled
        // Bit 2 = 0: DAC digital clock disabled
        // Bit 1 = 1: ADC analog clock enabled      --> Bit 1 / 0 standen nie im datenbaltt?
        // Bit 0 = 0: DAC analog clock disabled
        {0x01, 0x9A},

        // Register 0x02:
        // DIV_PRE = 0: No pre-divider
        // MULT_PRE = 1: Clock multiplier x2
        // PATHSEL = 0
        // DELYSEL = 0
        // 512 kHz BCLK -> 4.096 MHz internal clock
        {0x02, 0x18},

        // Register 0x03:
        // ADC_FSMODE = 0: Single speed
        // ADC_OSR = 16: 64 * Fs
        {0x03, 0x10},

        // Register 0x05:
        // ADC clock divider = 1 (no division)
        // DAC clock divider = 1 (unused)
        {0x05, 0x00},


        // =========================================
        // DIGITAL AUDIO INTERFACE
        // =========================================

        // Register 0x0A:
        // ADC serial output configuration
        // Bit 6 = 0: Output not muted
        // Bits 4:2 = 011: 16-bit samples
        // Bits 1:0 = 00: Standard I2S format
        {0x0A, 0x0C},


        // =========================================
        // ANALOG POWER CONFIGURATION
        // =========================================

        // Register 0x0D:
        // Bit 7 = 0: Analog circuits enabled
        // Bit 6 = 0: Bias generator enabled
        // Bit 5 = 0: ADC bias enabled
        // Bit 4 = 0: ADC reference enabled
        // Bit 3 = 1: DAC reference disabled
        // Bit 2 = 1: Internal reference enabled
        // Bits 1:0 = 10: VMID normal operation
        {0x0D, 0x0E},

        // Register 0x0E:
        // Bit 6 = 0: PGA enabled
        // Bit 5 = 0: ADC modulator enabled
        // Bit 4 = 0: Modulator reset disabled
        // Bit 3 = 0: Normal impedance
        // Bit 2 = 0: Normal reference mode
        {0x0E, 0x00},


        // =========================================
        // MICROPHONE CONFIGURATION
        // =========================================

        // Register 0x14:
        // Bit 6 = 0: Analog microphone
        // Bit 4 = 1: Select MIC1P / MIC1N
        // Bits 3:0 = 0000: PGA gain = 0 dB
        {0x14, 0x10},


        // =========================================
        // ADC CONFIGURATION
        // =========================================

        // Register 0x15:
        // ADC soft volume ramp disabled
        {0x15, 0x00},

        // Register 0x16:
        // Bit 5 = 1: Standard audio clock synchronization
        // Bit 4 = 0: Normal ADC polarity
        // Bit 3 = 0: ADC RAM clear disabled
        // Bits 2:0 = 000: ADC scale = 0 dB
        {0x16, 0x20},

        // Register 0x17:
        // ADC digital volume = 0 dB
        {0x17, 0xBF}

    };

    for (auto r : config)
    {
        if (!writeReg(r.reg, r.value))
        {
            return false;
        }
        delay(2);
    }

    return true;
}

bool setup_codec() {

    // I2C
    // Wire1.setSDA(codec::I2C_SDA);
    // Wire1.setSCL(codec::I2C_SCL);
    // Wire1.begin();
    // Wire1.setClock(400000);

    // I2S
    i2s.setDATA(I2S_DOUT);
    i2s.setBCLK(I2S_BCLK);
    i2s.setBitsPerSample(16);

    if (!i2s.begin(codec::SAMPLE_RATE)) {
        return false;
    }

    // Initialize codec AFTER starting I2S clocks
    if (!initCodec()) {
        return false;
    }

    return true;
}

void setup()
{
#if (ACTIVE_TEST_STATE != TEST_STATE_MCU_FLASH)

    Serial.begin(115200);

    // setup buttons interrupt
    // keine ahnung ob lambdas krass bad sind aber ich hab c++ in meinen händen und niemand kann mich aufhalten
    attachInterrupt(digitalPinToInterrupt(btn_0), [](){ task_handler.next_task(); }, FALLING);
    attachInterrupt(digitalPinToInterrupt(btn_1), [](){ task_handler.previous_task(); }, FALLING);

    // setup i2c
    Wire.setSDA(sensors::I2C_SDA);
    Wire.setSCL(sensors::I2C_SCL);
    Wire.setClock(400000);
    Wire1.setSDA(codec::I2C_SDA);
    Wire1.setSCL(codec::I2C_SCL);
    Wire1.setClock(400000);
    Wire.begin();   // sens i2c
    Wire1.begin();  // codec i2c

    while(imu.beginI2C(IMU_ADDR, Wire) != BMI2_OK)
    {
        Serial.println("Error: BMI270 not connected, check wiring and I2C address!");
        delay(1000);
    }

    while (!rtc.begin(&Wire))
    {
        Serial.println("Error: Couldn't find RTC");
        delay(1000);
    }

    if (!mmc.begin(MMC56X3_DEFAULT_ADDRESS, &Wire))
    {
        Serial.println("Error: MMC5603 not detected ... Check your wiring!");
        while (1) delay(100);
    }
    mmc.printSensorDetails();

    if (!setup_codec())
    {
        Serial.println("ES8311 initialization failed!");
        while (1) delay(100);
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

    // set log for lv
    lv_log_register_print_cb(lv_log_print_g_cb);

    task_handler.add_task(read_imu);
    task_handler.add_task(read_date);
    task_handler.add_task(read_mmc);
    task_handler.add_task(read_mic);
#endif
}

void loop()
{
#if (ACTIVE_TEST_STATE != TEST_STATE_MCU_FLASH)
    task_handler.execute();
    delay(100);
#endif
}
