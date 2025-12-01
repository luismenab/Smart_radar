# Projeto Final: Radar de Ré Web com RTOS (FreeRTOS)
'
Este repositório contém a implementação de um sistema embarcado de tempo real (Radar de Ré) utilizando o microcontrolador **ESP32-S3 (Heltec V3)**. O projeto foi desenvolvido como requisito final da disciplina de Sistemas Operacionais.

O sistema demonstra a aplicação prática de **Multitarefa, IPC, Sincronização e Exclusão Mútua**, integrando sensores físicos a um **Dashboard Web** hospedado no próprio chip.

<div align="center">
  <img src="utils/monitoramento_Ativo.jpeg" width="300px" />
  <img src="utils/Alerta_de_proximidade.jpeg" width="300px" />
</div>


---

## 🎯 Objetivos
Desenvolver uma aplicação robusta que atenda aos seguintes requisitos de S.O.:
1.  **Programação Concorrente:** Múltiplas tarefas rodando simultaneamente (Leitura, Lógica, WebServer).
2.  **Comunicação entre Processos (IPC):** Transferência segura de dados entre tarefas.
3.  **Sincronização:** Tratamento de interrupções de hardware com semáforos.
4.  **Exclusão Mútua:** Proteção de recursos compartilhados (Memória/Serial).

---

## 🛠️ Hardware Utilizado

* **Microcontrolador:** Heltec WiFi LoRa 32 V3 (ESP32-S3)
* **Sensor de Distância:** Ultrassônico HC-SR04
* **Interface de Saída:** LED Onboard (Alerta Visual)
* **Interface de Entrada:** Botão PRG (GPIO 0)

### 🔌 Pinout (Conexões Físicas)

| Componente | Pino Físico (Heltec) | GPIO (Software) | Função |
| :--- | :--- | :--- | :--- |
| **HC-SR04 Trig** | Header J3 / Pino 15 | **GPIO 34** | Disparo do Pulso |
| **HC-SR04 Echo** | Header J3 / Pino 16 | **GPIO 33** | Leitura do Retorno |
| **LED Alerta** | Onboard (LED_Write) | **GPIO 35** | Atuador de Perigo |
| **Botão Sistema** | Onboard (PRG) | **GPIO 0** | Interrupção (Ativar/Mudo) |

---

## 🚀 Como Executar

### Pré-requisitos
* **VS Code** com extensão **ESP-IDF** configurada.
* Drivers USB da Heltec V3 instalados.

### Compilação e Flash
1.  Clone este repositório.
2.  Abra no VS Code.
3.  Execute o **Build** (ícone de cilindro/lata de lixo).
4.  Conecte a placa via USB e execute o **Flash** (ícone de raio).
5.  Abra o **Monitor Serial** para ver os logs de debug.

### Acessando o Dashboard
Após iniciar, o ESP32 criará uma rede Wi-Fi própria (Access Point):

1.  Conecte seu celular/PC na rede Wi-Fi:
    * **SSID:** `RADAR_SO_LUIS`
    * **Senha:** `12345678`
2.  Abra o navegador e acesse:
    * 👉 **http://192.168.4.1**

---

## 🧠 Conceitos de Sistemas Operacionais Aplicados

O projeto utiliza o **FreeRTOS** como Kernel. A arquitetura segue o modelo **Produtor-Consumidor** com broadcasting para a Web.

### 1. Concorrência (Tasks)
O sistema é dividido em 3 Tarefas independentes gerenciadas pelo Scheduler:
* `task_sensor` (Produtor): Realiza a leitura física do HC-SR04 (Bit-banging preciso).
* `task_controlador` (Consumidor): Processa a lógica de negócio e controla o LED.
* `task_botao` (Evento): Gerencia o estado do sistema (Ativo/Pausado).
* *(Server Core)*: O servidor HTTP roda em tarefas internas do ESP-IDF (LwIP).

### 2. Comunicação Entre Processos (IPC) - Queues
Para evitar o uso de variáveis globais inseguras entre o Sensor e o Controle, utilizou-se uma Fila.
* **Código:** `xQueueSend` / `xQueueReceive`
* **Aplicação:** A *task_sensor* envia a distância (`float`) para a fila. A *task_controlador* fica bloqueada aguardando dados, garantindo desacoplamento temporal.

### 3. Sincronização e Interrupções - Semáforos Binários
A leitura do botão utiliza interrupção de hardware (ISR) para resposta imediata, sem gastar CPU com *polling*.
* **Conceito:** *Deferring Interrupt Processing*.
* **Fluxo:**
    1.  Botão pressionado -> ISR disparada.
    2.  ISR libera semáforo (`xSemaphoreGiveFromISR`).
    3.  `task_botao` acorda imediatamente (`xSemaphoreTake`) e trata o evento.

### 4. Exclusão Mútua (Mutex) - Região Crítica
O Servidor Web e as Tasks do sistema acessam variáveis globais compartilhadas (`web_distancia`, `web_sistema_ativo`).
* **Problema:** Condição de Corrida (Race Condition) se o servidor ler enquanto a task escreve.
* **Solução:** Um Mutex (`xSemaphoreCreateMutex`) protege o acesso a essas variáveis, garantindo atomicidade na leitura/escrita.

---

## 📂 Estrutura do Projeto

```text
PROJETO_FINAL/
├── CMakeLists.txt       # Configuração do Build System
├── sdkconfig            # Configurações do ESP32 (Hardware/WiFi)
├── README.md            # Documentação
├── main/
│   ├── CMakeLists.txt
│   └── main.c           # Código Fonte Principal
└── images/
    └── dashboard.png    # Screenshot do Projeto