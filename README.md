# Projeto de Estação de Sensores IoT - ESP32

Sistema de monitoramento em tempo real utilizando ESP32 que coleta dados de múltiplos sensores e envia via WiFi para um servidor HTTP.

## 📋 Descrição

Este projeto implementa uma estação de sensores completa que monitora:
- **Temperatura** (3 sensores diferentes)
- **Umidade**
- **Luminosidade**
- **Distância**

Os dados são coletados periodicamente e enviados via HTTP POST para um servidor remoto.

## 🔧 Sensores Suportados

| Sensor | Tipo | GPIO | Descrição |
|--------|------|------|-----------|
| **DS18B20** | Digital (OneWire) | GPIO 4 | Sensor de temperatura digital |
| **DHT22** | Digital (Single Wire) | GPIO 5 | Sensor de temperatura e umidade |
| **LM35** | Analógico (ADC) | GPIO 33 (ADC1_CH5) | Sensor de temperatura analógico |
| **MaxBotix** | Analógico (ADC) | GPIO 32 (ADC1_CH4) | Sensor de distância ultrassônico |
| **LDR** | Analógico (ADC) | GPIO 34 (ADC1_CH6) | Sensor de luminosidade |

## 📦 Requisitos

### Hardware
- ESP32 (qualquer variante com WiFi)
- Sensores listados acima
- Resistor pull-up 4.7kΩ (para DS18B20)
- Resistor pull-up 10kΩ (para DHT22)
- Fios e protoboard

### Software
- **ESP-IDF** v4.4 ou superior
- **Python 3.6+** (para ferramentas do ESP-IDF)
- **CMake 3.16+**
- **Git**

## 🚀 Instalação

### 1. Instalar ESP-IDF

Siga as instruções oficiais em: https://docs.espressif.com/projects/esp-idf/en/latest/esp32/get-started/

Resumo rápido:
```bash
mkdir -p ~/esp
cd ~/esp
git clone --recursive https://github.com/espressif/esp-idf.git
cd esp-idf
./install.sh esp32
. ./export.sh
```

### 2. Clonar o Projeto

```bash
git clone <url-do-repositorio>
cd sensor-project
```

### 3. Configurar o Projeto

Execute o menu de configuração:

```bash
idf.py menuconfig
```

#### Configurações Disponíveis:

**Menu: Configuração do Projeto → Configuração do WiFi**
- `WIFI_SSID`: Nome da rede WiFi
- `WIFI_PASSWORD`: Senha do WiFi
- `API_URL`: URL completa do servidor (ex: `http://18.116.33.88/api/dados`)
- `WIFI_MAX_RETRY`: Número máximo de tentativas de reconexão (padrão: 10)

**Menu: Configuração do Projeto → Configuração do Sensor DS18B20**
- `ONE_WIRE_GPIO`: GPIO do barramento 1-Wire (padrão: 5)
- `DS18X20_ADDR`: Endereço hexadecimal do sensor (opcional)

### 4. Compilar o Projeto

```bash
idf.py build
```

### 5. Flash e Monitoramento

Conecte o ESP32 via USB e execute:

```bash
idf.py -p /dev/ttyUSB0 flash monitor
```

> **Nota:** Ajuste `/dev/ttyUSB0` para a porta serial correta do seu sistema:
> - Linux: `/dev/ttyUSB0` ou `/dev/ttyACM0`
> - Windows: `COM3`, `COM4`, etc.
> - macOS: `/dev/cu.usbserial-*`

Para apenas fazer flash:
```bash
idf.py -p /dev/ttyUSB0 flash
```

Para apenas monitorar:
```bash
idf.py -p /dev/ttyUSB0 monitor
```

## 🔌 Diagrama de Conexões

```
ESP32                    Sensores
------                   -------
GPIO 4  ──────────────── DS18B20 (DATA)
                            │
                        4.7kΩ ──── VCC (3.3V)
                            │
                          GND

GPIO 5  ──────────────── DHT22 (DATA)
                            │
                        10kΩ ──── VCC (3.3V)
                            │
                          GND

GPIO 32 (ADC1_CH4) ───── MaxBotix (ANALOG OUT)
GPIO 33 (ADC1_CH5) ───── LM35 (VOUT)
GPIO 34 (ADC1_CH6) ───── LDR (um terminal)
                            │
                          GND (outro terminal)

Todos os sensores compartilham:
- VCC → 3.3V do ESP32
- GND → GND do ESP32
```

## 📊 Formato dos Dados Enviados

O sistema envia um JSON via HTTP POST com a seguinte estrutura:

```json
{
  "ldr": "1234 mV",
  "lm35": "25.50 ºC",
  "dht_temp": "24.30 ºC",
  "ds18b20": "25.10 ºC",
  "maxbotix": "150.50 cm",
  "dht_hum": "65.20 %"
}
```

### Mapeamento dos Atributos

| Atributo | Sensor | Unidade | Descrição |
|----------|--------|---------|-----------|
| `ldr` | LDR | mV | Tensão do sensor de luminosidade |
| `lm35` | LM35 | ºC | Temperatura do LM35 |
| `dht_temp` | DHT22 | ºC | Temperatura do DHT22 |
| `ds18b20` | DS18B20 | ºC | Temperatura do DS18B20 |
| `maxbotix` | MaxBotix | cm | Distância medida |
| `dht_hum` | DHT22 | % | Umidade relativa do ar |

## ⚙️ Configurações Técnicas

### Intervalo de Leitura
- **Padrão:** 5000ms (5 segundos)
- Definido em `READ_INTERMS` no código

### ADC (Conversor Analógico-Digital)
- **Unidade:** ADC1
- **Atenuação:** 12dB (leitura até ~3.1V)
- **Calibração:** Line Fitting (ESP32 original)

### WiFi
- **Modo:** Station (STA)
- **Autoreconexão:** Habilitada
- **Timeout HTTP:** 5000ms

## 📁 Estrutura do Projeto

```
sensor-project/
├── CMakeLists.txt              # Configuração principal do CMake
├── sdkconfig                   # Configurações do ESP-IDF
├── main/
│   ├── CMakeLists.txt          # Configuração do componente main
│   ├── Kconfig.projbuild       # Menu de configuração
│   └── station_example_main.c  # Código principal
├── components/
│   ├── dht/                    # Driver DHT11/DHT22
│   ├── ds18x20/                # Driver DS18B20
│   ├── onewire/                # Protocolo OneWire
│   ├── i2cdev/                 # Biblioteca I2C
│   └── esp_idf_lib_helpers/    # Helpers do ESP-IDF
└── README.md                   # Este arquivo
```

## 🐛 Troubleshooting

### Problema: WiFi não conecta
- Verifique SSID e senha no `menuconfig`
- Certifique-se de que a rede está no alcance
- Verifique os logs com `idf.py monitor`

### Problema: Sensores não são detectados
- **DS18B20:** Verifique o resistor pull-up de 4.7kΩ
- **DHT22:** Verifique o resistor pull-up de 10kΩ e o delay de 2s após inicialização
- Verifique as conexões de GND e VCC

### Problema: Valores ADC incorretos
- Verifique se os sensores estão conectados aos canais corretos
- GPIO 34 é apenas entrada (não tem pull-up interno)
- Certifique-se de que a tensão não excede 3.3V

### Problema: Erro de compilação
- Certifique-se de que o ESP-IDF está instalado e configurado
- Execute `. $HOME/esp/esp-idf/export.sh` antes de compilar
- Verifique se todas as dependências estão instaladas

### Problema: Dados não são enviados
- Verifique a URL da API no `menuconfig`
- Certifique-se de que o servidor está acessível
- Verifique os logs para mensagens de erro HTTP

## 📝 Logs e Debug

O projeto utiliza o sistema de logging do ESP-IDF. Para ver os logs:

```bash
idf.py monitor
```

Os principais tags de log são:
- `SUPER_SENSOR`: Logs gerais
- `SENSOR`: Detecção de sensores
- `LEITURA`: Valores lidos dos sensores
- `WIFI`: Status da conexão WiFi
- `HTTP`: Envios HTTP
- `NET`: Status da rede

## 🔄 Modificando o Código

### Alterar Intervalo de Leitura

Edite `main/station_example_main.c`:

```c
#define READ_INTERMS 5000  // Altere para o valor desejado em ms
```

### Alterar Pinagem

Edite `main/station_example_main.c`:

```c
#define PIN_DS18B20         4   // Altere conforme necessário
#define PIN_DHT22           5   // Altere conforme necessário
#define PIN_MAXBOTIX        ADC_CHANNEL_4 // GPIO 32
#define PIN_LM35            ADC_CHANNEL_5 // GPIO 33
#define PIN_LDR             ADC_CHANNEL_6 // GPIO 34
```

> **Importante:** GPIO 34, 35, 36, 39 são apenas entrada e não possuem pull-up interno.

## 📚 Referências

- [Documentação ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/latest/)
- [ESP32 ADC Documentation](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/peripherals/adc.html)
- [ESP32 WiFi Documentation](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/network/esp_wifi.html)

## 📄 Licença

Este projeto utiliza componentes com licenças BSD. Consulte os arquivos LICENSE em cada componente para mais detalhes.

## 👤 Autor

Projeto desenvolvido para sistema de monitoramento em tempo real.

---

**Última atualização:** 2024
