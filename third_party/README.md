# Bundled build dependencies

This checkout contains the dependencies needed to compile the MiniScope target
without referring to a neighboring project or a separately installed TivaWare.
The compiler and Keil device pack remain prerequisites of the IDE.

- `TivaWare/`: selected TI TivaWare 2.2.0.295 DriverLib sources and the headers
  they use, copied from the existing local TI library. Original copyright and
  redistribution notices remain in each file. The selected drivers are ADC,
  CPU, FPU, GPIO, interrupt, PWM, SSI, system control, SysTick, timer, UART and
  uDMA. These files are compiled as source, rather than linking a binary library.
- `CMSIS/`: ARM CMSIS 5.9.0 Core headers from the installed ARM device pack.
  Its license is retained in `CMSIS/LICENSE.txt`.
- `TM4C_DFP/`: TM4C123GH6PM device headers from Keil TM4C_DFP 1.1.0.
  Original file notices are retained.

The startup assembly and system initialization source in `../startup/` also
come from Keil TM4C_DFP 1.1.0. In the assembly, the stack is increased to 4 KiB
and the ADC0 SS3 vector is named `ADC0Seq3_Handler` to match the application.
The existing `SysTick_Handler` vector resolves to the application handler.
