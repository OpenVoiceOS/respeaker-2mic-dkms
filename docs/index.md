# ReSpeaker 2-Mic HAT driver

| Page | Contents |
| :--- | :--- |
| [install.md](install.md) | Install, remove and test the driver |
| [patterns.md](patterns.md) | Every sysfs attribute, module parameter and input event |
| [audio.md](audio.md) | The mixer settings and the ALSA configuration |

## Hardware

| Part | Connection |
| :--- | :--- |
| WM8960 codec | I2C1 address 0x1a, I2S |
| 3 APA102 LEDs | SPI0 MOSI (GPIO10), SCLK (GPIO11) |
| Button | GPIO17, active low |
| Speaker | JST connector of the codec speaker output |
