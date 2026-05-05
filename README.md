# buck_open_loop

Firmware en ESP-IDF para operar un convertidor buck asincronico en lazo abierto sobre ESP32-C6. El proyecto genera una senal PWM para el MOSFET high-side, mide la tension de salida mediante ADC continuo y permite aplicar un escalon de duty cycle desde la consola UART para observar la respuesta dinamica del convertidor.

## Descripcion

Este repositorio esta orientado a pruebas experimentales de un buck asincronico, especialmente para caracterizacion, adquisicion de respuesta al escalon y validacion de hardware antes de avanzar hacia control en lazo cerrado.

El firmware:

- Configura el periferico MCPWM para generar PWM de conmutacion.
- Maneja un unico interruptor activo, Q1 high-side, con diodo de rueda libre.
- Inicializa el ADC en modo continuo para muestrear la tension de salida.
- Convierte la lectura ADC a tension real usando la relacion del divisor resistivo.
- Ejecuta un cambio de duty cycle bajo comando UART.
- Reporta periodicamente `Vout` y `duty` por el monitor serie.

## Plataforma

| Elemento | Valor |
| --- | --- |
| Microcontrolador | ESP32-C6 |
| Framework | ESP-IDF |
| Lenguaje | C |
| Sistema de build | CMake / Ninja, via `idf.py` |
| Flash configurada | 2 MB |
| Frecuencia FreeRTOS | 100 Hz |

## Hardware Esperado

El firmware asume un convertidor buck asincronico:

- MOSFET high-side comandado por PWM.
- Diodo de rueda libre como elemento de recirculacion.
- Divisor resistivo conectado desde `Vout` al ADC del ESP32-C6.
- Driver de compuerta adecuado entre el ESP32-C6 y el MOSFET, si el hardware lo requiere.

### Asignacion de Pines

| Senal | GPIO / Canal | Descripcion |
| --- | --- | --- |
| PWM high-side | GPIO6 | Comando de compuerta para Q1 |
| Medicion Vout | ADC1 CH0 / GPIO2 | Entrada analogica desde divisor resistivo |
| UART monitor | UART0 | Consola serie a 115200 baudios |

## Parametros Principales

Los parametros electricos y de muestreo se encuentran separados por modulo:

### PWM

Archivo: `main/buck_pwm.h`

| Parametro | Valor actual | Descripcion |
| --- | ---: | --- |
| `BUCK_FREQ_HZ` | 10000 Hz | Frecuencia de conmutacion |
| `BUCK_TIMER_RESOLUTION_HZ` | 10000000 Hz | Resolucion del timer MCPWM |
| Periodo PWM | 1000 ticks | Resultado de `10 MHz / 10 kHz` |
| Resolucion de duty | 0.1 % por tick | Para el periodo actual |
| `DUTY_MAX` | 900 ticks | Limite superior, equivalente a 90 % |
| `DUTY_MIN` | 0 ticks | Limite inferior |

### ADC

Archivo: `main/buck_adc.h`

| Parametro | Valor actual | Descripcion |
| --- | ---: | --- |
| `BUCK_ADC_CHANNEL` | `ADC_CHANNEL_0` | ADC1 CH0, GPIO2 en ESP32-C6 |
| `BUCK_ADC_ATTEN` | `ADC_ATTEN_DB_12` | Atenuacion para rango ampliado |
| `BUCK_ADC_SAMPLE_HZ` | 10000 Hz | Frecuencia de muestreo |
| `BUCK_ADC_VMAX` | 3.1 V | Tension maxima estimada en el pin ADC |
| `BUCK_ADC_RESOLUTION` | 4095 | Resolucion de 12 bits |
| `BUCK_ADC_DIVISOR` | 4.27 | Relacion del divisor resistivo `(R1 + R2) / R2` |

### Escalon de Duty

Archivo: `main/main.c`

| Parametro | Valor actual | Descripcion |
| --- | ---: | --- |
| `DUTY_INICIAL` | 20.0 % | Duty aplicado antes del escalon |
| `DUTY_STEP` | 40.0 % | Duty aplicado despues del comando UART |

## Arquitectura del Firmware

```text
.
+-- CMakeLists.txt
+-- sdkconfig
`-- main
    +-- CMakeLists.txt
    +-- main.c
    +-- buck_pwm.c
    +-- buck_pwm.h
    +-- buck_adc.c
    `-- buck_adc.h
```

### Modulos

| Modulo | Responsabilidad |
| --- | --- |
| `main.c` | Inicializacion general, tareas FreeRTOS, comando UART y aplicacion del step |
| `buck_pwm.c/h` | Configuracion MCPWM, generador PWM, start/stop y ajuste de duty |
| `buck_adc.c/h` | Configuracion ADC continuo, lectura de muestras y conversion a voltaje |

## Flujo de Ejecucion

1. `app_main()` crea el semaforo de sincronizacion del ADC.
2. Se inicializa MCPWM con duty inicial configurado.
3. Se crean dos tareas FreeRTOS:
   - `tarea_monitor`: lee `Vout`, registra datos y aplica el step pendiente.
   - `tarea_uart`: espera el caracter `s` o `S` por UART.
4. Se inicializa y arranca el ADC continuo.
5. Se espera brevemente y se habilita el PWM.
6. El sistema queda reportando mediciones y esperando el comando de step.

## Requisitos

- ESP-IDF instalado y exportado en el entorno.
- Toolchain compatible con ESP32-C6.
- Placa ESP32-C6 conectada por USB.
- Etapa buck correctamente instrumentada.

Para verificar el entorno:

```bash
idf.py --version
```

## Compilacion y Carga

Configurar el target:

```bash
idf.py set-target esp32c6
```

Compilar:

```bash
idf.py build
```

Flashear y abrir monitor serie:

```bash
idf.py -p <PUERTO> flash monitor
```

Ejemplos de puerto:

- Windows: `COM5`
- Linux: `/dev/ttyUSB0` o `/dev/ttyACM0`
- macOS: `/dev/cu.usbmodemXXXX`

Salir del monitor serie:

```text
Ctrl + ]
```

## Uso

Al iniciar, el firmware configura el duty inicial y comienza a medir la salida. En el monitor serie se veran mensajes similares a:

```text
Buck asincronico - lazo abierto con step UART
Duty inicial: 20.0% -> duty step: 40.0%
PWM activo. Esperando comando de step...
```

Para aplicar el escalon:

1. Abrir el monitor serie con `idf.py monitor`.
2. Escribir `s` o `S`.
3. El firmware actualiza el duty a `DUTY_STEP`.
4. El evento queda marcado en logs con `[STEP]`.

Ejemplo:

```text
[STEP] duty -> 40.0%  Vout = 5.32 V
[  100] Vout = 5.48 V  duty = 40.0%
```

## Calibracion de Medicion

La tension reportada se calcula asi:

```text
v_pin = (raw / 4095) * BUCK_ADC_VMAX
vout  = v_pin * BUCK_ADC_DIVISOR
```

Antes de usar los datos para analisis cuantitativo, ajustar:

- `BUCK_ADC_VMAX` segun el rango real del ADC con la atenuacion configurada.
- `BUCK_ADC_DIVISOR` segun los valores reales de las resistencias.
- El filtrado externo y el punto de medicion para evitar ruido excesivo de conmutacion.

## Consideraciones de Seguridad

Este firmware controla una etapa de potencia en lazo abierto. Usarlo con precaucion:

- Validar el PWM con osciloscopio antes de conectar la etapa de potencia.
- Empezar con bajo voltaje de entrada y limite de corriente en la fuente.
- Verificar que el duty maximo sea seguro para la relacion de conversion esperada.
- No conectar el ADC directamente a `Vout`; usar siempre un divisor dentro del rango permitido.
- Asegurar que la tierra del ESP32-C6 y la etapa de potencia esten referenciadas correctamente.
- Considerar protecciones externas contra sobrecorriente, sobretension y temperatura.

## Alcance Actual

Implementado:

- PWM MCPWM para buck asincronico.
- Ajuste de duty en porcentaje y ticks.
- ADC continuo para medicion de salida.
- Step de duty por UART.
- Logs periodicos para adquisicion basica.

No implementado todavia:

- Control en lazo cerrado.
- Proteccion por software ante sobretension o sobrecorriente.
- Calibracion ADC con curvas o eFuse.
- Registro persistente de datos.
- Interfaz de comandos para modificar duty dinamicamente.

## Notas para Desarrollo

Despues de cambiar parametros de hardware, recompilar y probar progresivamente:

```bash
idf.py build
idf.py -p <PUERTO> flash monitor
```

Archivos generados como `build/` no son necesarios para entender el codigo fuente del proyecto y normalmente no se versionan en Git.

## Licencia

Este repositorio aun no define una licencia. Antes de publicarlo o reutilizarlo en otros proyectos, agregar un archivo `LICENSE` acorde al uso previsto.
