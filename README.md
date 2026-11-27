# Cosmo Robot — Raspberry Pi Zero W

Versão Linux do Cosmo Robot, projeto da IEEE RAS UEFS. Esta branch registra a migração gradual da lógica originalmente desenvolvida para o RP2040 para a Raspberry Pi Zero W (BCM2835, ARMv6), utilizando C e as interfaces de dispositivos do Linux.

## Estado atual — 27/11/2026

A primeira etapa da migração foi validada em bancada: um módulo OLED SSD1306 de 128 × 64 pixels inicializou e exibiu os olhos do Cosmo pela interface I²C de hardware da Raspberry Pi Zero W.

- [x] Configuração do Raspberry Pi OS e acesso remoto por SSH.
- [x] Compilação nativa da aplicação em C.
- [x] Comunicação I²C pelo barramento `/dev/i2c-1`, endereço `0x3C`.
- [x] Inicialização do SSD1306 e renderização dos olhos.
- [x] Migração da lógica de animação e da interface de comandos de expressão.
- [ ] Validar execução sem entrada padrão e inicialização automática no boot.
- [ ] Migrar botão, sensores infravermelho e ultrassônico e integrar a lógica de percepção.
- [ ] Validar captura do microfone INMP441 e investigar reconhecimento de voz compatível com ARMv6.
- [ ] Integrar câmera CSI.
- [ ] Avaliar, por meio de testes, uma arquitetura híbrida com RP2040.

A versão atual é um protótipo da interface visual. As funcionalidades presentes na versão RP2040 ainda não estão integralmente disponíveis nesta branch.

## Hardware e ligação do OLED

Montagem utilizada no teste de bancada:

| Sinal do módulo OLED | Pino físico da Pi Zero W | Função |
| --- | ---: | --- |
| VCC | 2 | 5 V (módulo utilizado no teste) |
| GND | 6 | Terra |
| SDA | 3 | GPIO2 / SDA1 |
| SCK (SCL) | 5 | GPIO3 / SCL1 |

**Atenção:** a alimentação em 5 V funcionou com o módulo utilizado na bancada após a correção das outras falhas. Isso não significa que todos os módulos SSD1306 exijam ou aceitem 5 V. Consulte as especificações do módulo. Os GPIOs da Raspberry Pi operam em 3,3 V e não são tolerantes a 5 V. Antes de ligar SDA e SCK à Pi, confirme que o módulo não possui pull-ups para 5 V nesses sinais (verifique o circuito e meça as linhas com o módulo alimentado e desconectado dos GPIOs). Se necessário, utilize adequação de nível lógico bidirecional apropriada para I²C.

Desligue a placa antes de alterar as conexões. Identifique o pino físico 1 pela marcação da PCB e pelo pinout oficial, evitando confundir numeração física com GPIO BCM ou inverter a orientação do conector.

O código atual controla um endereço I²C e um framebuffer; o uso de dois olhos no mesmo display não equivale ao suporte a dois módulos OLED independentes.

## Configuração do Linux

No Raspberry Pi OS, habilite o I²C de hardware em `/boot/firmware/config.txt`:

```ini
dtparam=i2c_arm=on
dtparam=i2c_arm_baudrate=100000
```

A frequência de 100 kHz foi a configuração utilizada durante o diagnóstico. Não mantenha um overlay `i2c-gpio` utilizando simultaneamente os GPIOs 2 e 3. Reinicie a placa após a alteração.

```bash
ls -l /dev/i2c-*
pinctrl get 2-3
```

O barramento esperado é `/dev/i2c-1`, com os GPIOs 2 e 3 associados às funções SDA1 e SCL1 (ALT0).

Se houver acesso à internet, as ferramentas opcionais de diagnóstico podem ser instaladas na Raspberry:

```bash
sudo apt update
sudo apt install i2c-tools
i2cdetect -l
sudo i2cdetect -y 1 0x3c 0x3d
```

O dispositivo testado respondeu no endereço `0x3C`. O acesso ao barramento exige as permissões correspondentes; verifique o proprietário e o grupo de `/dev/i2c-1` caso ocorra erro de permissão.

## Compilação e execução

Clone a branch e entre no diretório:

```bash
git clone -b linux https://github.com/StheffannyNAlves/Cosmo-Robot.git
cd Cosmo-Robot
```

### GCC (compilação nativa na Raspberry)

A compilação abaixo não depende de CMake, do Pico SDK ou de bibliotecas externas para o OLED.

```bash
gcc -std=c11 -D_POSIX_C_SOURCE=200809L \
    -Wall -Wextra -Wpedantic -Iinclude \
    src/main.c src/ssd1306.c src/eyes.c \
    -o cosmo_linux

./cosmo_linux
```

### CMake

Alternativamente, com GCC, CMake (3.16 ou superior) e um gerador de build instalados:

```bash
cmake -S . -B build-linux
cmake --build build-linux
./build-linux/cosmo_linux
```

Execute na Raspberry Pi com acesso ao dispositivo I²C. Um binário compilado nativamente em um notebook x86-64 não pode ser executado diretamente na Pi Zero W.

### Comandos de interação

Durante a execução, digite um comando por linha:

| Tipo | Comandos |
| --- | --- |
| Expressões | `E:NORMAL`, `E:FELIZ`, `E:BRAVO`, `E:TRISTE`, `E:SURPRESO`, `E:CONFUSO` |
| Expressões adicionais | `E:SONOLENTO`, `E:ANIMADO`, `E:APAIXONADO`, `E:CURIOSO`, `E:ASSUSTADO`, `E:ATENTO` |
| Ações | `A:PISCAR`, `A:ESQUERDA`, `A:DIREITA`, `A:CENTRO` |

As animações espontâneas continuam enquanto o programa aguarda comandos. A implementação utiliza uma máquina de estados para piscar e movimentar os olhos, com reações temporárias e retorno ao estado normal. Pressione Ctrl+C para solicitar o encerramento e a liberação dos recursos do display.

## Organização do código

```text
.
├── CMakeLists.txt
├── include/
│   ├── eyes.h
│   └── ssd1306.h
└── src/
    ├── main.c
    ├── eyes.c
    └── ssd1306.c
```

| Arquivo | Responsabilidade |
| --- | --- |
| `main.c` | Laço principal, máquina de estados, temporização, interpretação de comandos e encerramento. |
| `eyes.c` | Lógica de desenho das expressões faciais. |
| `ssd1306.c` | Acesso ao I²C em user space, inicialização do display, framebuffer e primitivas gráficas. |
| `include/` | Interfaces públicas dos módulos. |
| `CMakeLists.txt` | Configuração de compilação C11 e avisos do compilador. |

### Da versão RP2040 para Linux

Nesta etapa, o Pico SDK foi substituído pelas interfaces do Linux e POSIX nas partes dependentes da plataforma:

| Operação | Implementação Linux |
| --- | --- |
| Acesso ao I²C | `open()`, `ioctl(I2C_SLAVE)`, `write()`, `close()` |
| Temporização | `clock_gettime(CLOCK_MONOTONIC)` e `nanosleep()` |
| Entrada de comandos | `poll()` e `read()` sobre a entrada padrão |
| Encerramento | Tratamento de SIGINT e SIGTERM |

O driver SSD1306 utiliza um framebuffer de 1.024 bytes, envio em lotes de até 128 bytes de dados e verificação de erros de transferência. A aplicação permanece em um único fluxo de execução nesta etapa; threads não foram implementadas.

## Registro de bancada — 27/11/2026

Durante a integração, as primeiras tentativas de inicialização retornaram erros de entrada/saída (`EIO`) e ausência de resposta no endereço (`ENXIO` no teste com I²C por software). Foram investigados o Device Tree, a associação dos GPIOs, o controlador de hardware, o driver em C e a comunicação independente da aplicação.

A equipe identificou três problemas físicos sucessivos:

| Problema | Evidência / correção |
| --- | --- |
| Orientação invertida do conector | A numeração dos pinos físicos estava sendo interpretada incorretamente. A orientação foi corrigida. |
| Falha na soldagem dos headers | Medições nos pontos dourados da PCB indicaram ausência da tensão esperada. Daniel corrigiu a soldagem; posteriormente foi confirmada a alimentação de 3,3 V nos pontos correspondentes. |
| Alimentação do módulo OLED | O módulo usado no teste funcionou com VCC no pino físico 2 (5 V), após a correção das falhas anteriores. A compatibilidade dos níveis lógicos deve ser verificada conforme descrito acima. |

O teste de comunicação independente do programa, por meio de Python, passou a receber ACK em `0x3C` no barramento de hardware. A aplicação em C então inicializou o display e renderizou os olhos com sucesso.

O overlay de I²C por software foi utilizado apenas como experimento de diagnóstico; a versão funcional voltou ao controlador de hardware.

**Lição de bancada:** antes de alterar o software, conferir orientação, alimentação, referência de terra, continuidade entre o header e a PCB e níveis lógicos. Um erro reportado pelo driver não identifica, por si só, a origem da falha.

## Próxima etapa: funcionamento sem terminal

O código atual trata o fim da entrada padrão sem interromper o laço de animação. O teste a realizar na bancada é:

```bash
./cosmo_linux </dev/null
```

A expectativa é que os olhos continuem se movimentando e piscando sem comandos digitados. Esse teste não equivale à inicialização automática.

Após validá-lo, a proposta é configurar um serviço `systemd` que inicie o executável durante o boot e registre os logs no journal. A configuração do serviço e seu teste após reinicialização ainda estão pendentes. O terminal deverá continuar disponível como interface de diagnóstico durante o desenvolvimento.

## Evolução da arquitetura

A migração dos demais componentes deve preservar as regras de percepção e comportamento da versão RP2040, adaptando a aquisição de dados às interfaces do Linux.

Uma arquitetura híbrida está em discussão: a Raspberry Pi Zero W poderia assumir áudio, câmera e decisões de alto nível, enquanto um RP2040 dedicado ao projeto poderia controlar periféricos e executar tarefas sensíveis à temporização. Essa alternativa ainda não foi implementada nem aprovada como arquitetura definitiva. A comparação deve considerar latência, uso de CPU e RAM, precisão dos sensores e estabilidade das animações. O notebook de desenvolvimento não é parte permanente do robô.

## Referências técnicas

- [Configuração da Raspberry Pi](https://www.raspberrypi.com/documentation/computers/configuration.html)
- [GPIO e pinagem da Raspberry Pi](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html#gpio)
- [Interface I²C em user space — Linux Kernel](https://docs.kernel.org/i2c/dev-interface.html)
- [Códigos de falha I²C — Linux Kernel](https://docs.kernel.org/i2c/fault-codes.html)
- [Versão RP2040 do Cosmo](https://github.com/IEEE-RAS/Cosmo-Robot/tree/cosmo_rp2040)
