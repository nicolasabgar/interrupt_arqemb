#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/sensor.h>

// configurar ADC
#define ADC_RESOLUTION      12
#define ADC_GAIN            ADC_GAIN_1
#define ADC_REFERENCE       ADC_REF_INTERNAL
#define ADC_ACQUISITION_TIME ADC_ACQ_TIME_DEFAULT
#define ADC_CHANNEL_ID      0  //Canal do ADC, veja a pinagem
#define ADC_VREF_MV         3300

static int16_t sample_buffer;
const struct device *adc_dev = DEVICE_DT_GET(DT_NODELABEL(adc0));
struct adc_sequence sequence = {
    .channels    = BIT(ADC_CHANNEL_ID),
    .buffer      = &sample_buffer,
    .buffer_size = sizeof(sample_buffer),
    .resolution  = ADC_RESOLUTION,
};

// configurar acelerometro
static const struct device *const accel = DEVICE_DT_GET(DT_NODELABEL(mma8451q));

// definir botao
#define BUTTON_NODE DT_NODELABEL(user_button_0)
static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(BUTTON_NODE, gpios);
static struct gpio_callback button_cb_data;




#define STACK_SIZE 4096
#define PRIORITY 5

// definir funcoes das threads
void adc_thread(void *arg1, void *arg2, void *arg3) {
    while (1) {
        int err = adc_read(adc_dev, &sequence);
        if (err != 0) {
            printk("Falha na leitura do ADC: %d\n", err);
        } else {
            int32_t mv = sample_buffer;
            adc_raw_to_millivolts(ADC_VREF_MV, ADC_GAIN, ADC_RESOLUTION, &mv);
            printk("ADC: %d (raw), %d mV\n", sample_buffer, mv);
        }
        k_sleep(K_MSEC(500));
    }
}

uint32_t tempo_ms = 0;
void acc_thread(void *arg1, void *arg2, void *arg3) {
    while (1) {
        struct sensor_value accel_x, accel_y, accel_z;
        int ret;
        ret = sensor_sample_fetch(accel);
        if (ret) {
            printk("Erro ao ler sensor: %d\n", ret);
            k_sleep(K_MSEC(1000));
            tempo_ms += 1000;
            continue;
        }
        // Obter valores dos eixos X, Y e Z
        sensor_channel_get(accel, SENSOR_CHAN_ACCEL_X, &accel_x);
        sensor_channel_get(accel, SENSOR_CHAN_ACCEL_Y, &accel_y);
        sensor_channel_get(accel, SENSOR_CHAN_ACCEL_Z, &accel_z);
        // Formato: T: tempo_ms, X: valor, Y: valor, Z: valor
        printk("T: %u, X: %d.%06d, Y: %d.%06d, Z: %d.%06d\r\n", 
               tempo_ms,
               accel_x.val1, abs(accel_x.val2),
               accel_y.val1, abs(accel_y.val2),
               accel_z.val1, abs(accel_z.val2));
        k_sleep(K_MSEC(1000));
    }
}

// Setar threads
K_THREAD_DEFINE(adc_tid, STACK_SIZE, adc_thread,
                NULL, NULL, NULL,
                PRIORITY, 0, 0);

K_THREAD_DEFINE(acc_tid, STACK_SIZE, acc_thread,
                NULL, NULL, NULL,
                PRIORITY, 0, 0);   


// funcao de interrupcao
bool modo_completo = false;

void button_isr(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
    if (modo_completo) {
        k_thread_suspend(acc_tid);
        modo_completo = false;
    } else {
        k_thread_resume(acc_tid);
        modo_completo = true;
    }
}


int main(void) {  

    // configurar botao
    gpio_pin_configure_dt(&button, GPIO_INPUT | GPIO_PULL_UP);

    // configurar interrupcao
    gpio_pin_interrupt_configure_dt(&button, GPIO_INT_EDGE_FALLING);
    gpio_init_callback(&button_cb_data, button_isr, BIT(button.pin));
    gpio_add_callback(button.port, &button_cb_data);

    // inicializar adc
    if (!device_is_ready(adc_dev)) {
        printk("ADC não está pronto\n");
        return -1;
    }

    struct adc_channel_cfg channel_cfg = {
        .gain = ADC_GAIN,
        .reference = ADC_REFERENCE,
        .acquisition_time = ADC_ACQUISITION_TIME,
        .channel_id = ADC_CHANNEL_ID,
        .differential = 0,
    };

    if (adc_channel_setup(adc_dev, &channel_cfg) != 0) {
        printk("Erro ao configurar canal ADC\n");
        return -1;
    }

    // inicializar acelerometro
    if (!device_is_ready(accel)) {
        printk("ERRO: Acelerometro nao esta pronto!\n");
        return -1;
    }

    printk("Acelerometro inicializado com sucesso!\n");

    

    while (1)
    {
        k_sleep(K_FOREVER);
    }

    return 0;
}