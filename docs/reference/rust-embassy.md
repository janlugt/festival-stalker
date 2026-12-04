# Rust + Embassy support

Sources (read 2026-12-04):

- https://github.com/embassy-rs/embassy (README)
- https://github.com/atsamd-rs/atsamd (README) and https://github.com/atsamd-rs/atsamd/tree/master/boards/feather_m0
- https://docs.rs/crate/atsamd-hal/latest/features
- https://github.com/lora-rs/lora-rs and https://github.com/lora-rs/lora-rs/tree/main/lora-phy

## Embassy

- HALs maintained by the Embassy project: `embassy-stm32`, `embassy-nrf`,
  `embassy-rp` (RP2040 and RP23xx, i.e. RP2350), `embassy-mspm0`,
  `embassy-mcxa`.
- External HALs it links to: esp-rs, ch32-hal, mpfs-hal, py32-hal, ra-hal.
  SAMD/atsamd is not listed.
- It says the lora-rs project provides an async LoRa/LoRaWAN stack that
  works well on Embassy.

## atsamd-hal (SAMD21, Feather M0)

- Latest version 0.23.4 (release date not shown).
- The `async` feature adds async SPI, I²C, USART, DMAC, EIC (pin
  interrupts), timers and ADC, built on `embedded-hal-async` 1.0 and
  `embassy-sync`. The SAMD21G is listed as supported.
- You bring your own executor (e.g. `embassy-executor` or RTIC).
- There is no `embassy-time` driver. The only time features are for RTIC.
- There is a Tier 1 `feather_m0` BSP, but no RFM95/LoRa support or example.

## lora-phy

- Supports SX126x and SX127x (SX1272, SX1276) radios.
- Supports LoRaWAN and point-to-point (P2P).
- Works with any HAL that implements `embedded-hal(-async)`, through the
  `InterfaceVariant` trait.
- Examples exist for STM32WL, STM32L0, nRF52840 and RP Pico. None for SAMD21.

## Conclusion for this project

- The prototype uses Arduino/C++ on the Feather M0. Rust there would need a
  hand-written `embassy-time` driver and SX1276 glue code.
- The final board uses an RP2350/RP2040 (`embassy-rp`) with an SX1262
  (`lora-phy`).
