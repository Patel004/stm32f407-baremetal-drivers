# TIM — General-Purpose Timer (PWM Mode)

## Register Init Sequence

```
1. RCC->APBxENR |= TIMxEN + read-back    // enable timer clock (APB1 for TIM2-5, APB2 for TIM1/8)
2. tim->CR1 = 0; CR2 = 0; SMCR = 0      // reset to known state, CEN=0
3. tim->PSC = psc                         // prescaler (÷(psc+1))
4. tim->ARR = arr                         // period (counter counts 0..arr)
5. tim->CR1 |= ARPE                       // buffer ARR (takes effect at UEV)
6. tim->CCMR1 = OC1M_PWM1 | OC1PE | OC2M_PWM1 | OC2PE  // CH1+CH2 PWM mode
7. tim->CCMR2 = OC3M_PWM1 | OC3PE | OC4M_PWM1 | OC4PE  // CH3+CH4 PWM mode
8. tim->CCER = CC1E | CC2E | CC3E | CC4E // enable all four channel outputs
8b. [TIM1/TIM8 only] tim->BDTR |= MOE   // Main Output Enable — advanced timers only
9. tim->CCR1/2/3/4 = 0                   // initial duty cycle = 0%
10. tim->EGR = UG                         // force update event: load PSC/ARR shadows
11. tim->CR1 |= CEN                       // start the counter
```

### Why each step is in this order

**Step 2 (disable before config)**: The counter is free-running once CEN=1. Writing PSC/ARR/CCMR while CEN=1 takes effect at the next update event (if preload is enabled) or immediately (if not), which could produce a runt PWM pulse during configuration.

**Step 5 (ARPE before EGR+UG)**: With ARPE=0, writing ARR immediately changes the period, possibly causing the counter to skip an update event or wrap prematurely if it's already past the new ARR value. With ARPE=1, the new ARR is held in the shadow register and applied cleanly at the next update event — no glitch.

**Step 6/7 (CCMR before CCER)**: The channel mode must be configured before the output is enabled. If CCER enables the output first, the channel is briefly in output-compare mode (the default), which could drive the pin to an unexpected level.

**Step 8b (BDTR MOE for TIM1/TIM8)**: TIM1 and TIM8 are "advanced-control timers" and include a Break and Dead-Time Register (BDTR). The Main Output Enable (MOE) bit in BDTR acts as a master gate that must be set to 1 before any channel output appears on a pin — even if CCxE is set in CCER. General-purpose timers (TIM2–5) do not have BDTR, so MOE is irrelevant for them. Forgetting MOE on an advanced timer results in PWM that appears correct in the registers but never appears on the output pin.

**Step 10 (EGR=UG force update)**: PSC and ARR both have shadow registers. The shadow is updated on an Update Event (UEV), which normally occurs at counter overflow/underflow. Writing UG=1 forces an immediate UEV, loading the new PSC and ARR values into their shadows right now. Without this step, the first PWM period uses the reset-default shadow values (often 0), giving a single-count glitch before the configured period starts.

**Step 11 (CEN last)**: The counter starts at the first rising edge after CEN=1. At this point all configuration is in the shadow registers and stable.

## PWM Frequency Math

```
Timer clock (TIM4 on APB1 with PPRE1=÷4):
  f_tim = 2 × APB1 = 2 × 42 = 84 MHz
  (Rule: when APBx prescaler ≠ 1, the timer clock is 2× the APBx clock)

PWM frequency = f_tim / ((PSC+1) × (ARR+1))
             = 84,000,000 / (84 × 1000)
             = 1,000 Hz = 1 kHz

Resolution: duty can be set to 0…999 (1000 steps = 0.1% per step)
```

## PWM Mode 1 vs Mode 2

- **Mode 1**: output HIGH while counter < CCR, LOW when counter ≥ CCR.
  - At CCR=0: output is always LOW (0% duty).
  - At CCR=ARR: output is always HIGH (100% duty).
- **Mode 2**: output LOW while counter < CCR, HIGH when counter ≥ CCR (inverted).

OCXM[2:0] encoding: 110=Mode 1, 111=Mode 2. Mode 1 is the conventional choice.

## CCR Preload (OCxPE)

With OCxPE=0, writing CCR takes effect immediately, potentially mid-cycle:
if the counter is at 500 and you write CCR=300, the output immediately goes low
(or high, depending on mode) for the rest of the cycle — a visual glitch.

With OCxPE=1, the new CCR is held in a shadow register and applied at the
next UEV (counter overflow), giving a clean transition at period boundaries.

## Common Bugs

1. **Forgetting EGR=UG after writing PSC/ARR.** First period has wrong timing because shadow registers still hold reset defaults (0 for both = minimum prescaler, minimum period).

2. **Forgetting BDTR MOE on TIM1 or TIM8.** Channel outputs are configured and enabled in CCER, but nothing appears on the pin. The BDTR MOE bit is a master output gate specific to advanced-control timers — it must be set to 1 independently of CCxE. General-purpose timers do not have this bit.

3. **Timer clock = APB1 (42 MHz) instead of 2×APB1 (84 MHz).** Frequency is half expected. This happens because RM0090 §6.2 says timers get 2× the APBx clock ONLY when the APBx prescaler ≠ 1. With PPRE1=1 (no divide), the timer gets 1× APB1.

4. **GPIO pin not set to the correct AF.** PWM waveform is computed internally but never appears on the pin because MODER is still GPIO output (01). AF mode (10) with the correct AFR value is required (e.g., AF2 for TIM4 channels on PD12–15).

5. **CCR > ARR.** The counter never reaches CCR, so the output stays high (Mode 1) for the entire period — 100% duty regardless of CCR value. Clamp CCR ≤ ARR in the driver.

## Common Pitfalls & Design Questions

**Q1: What's the difference between TIM_CR1_ARPE and TIM_CCMR1_OC1PE? Why enable both?**

ARPE is the Auto-Reload Preload Enable — it double-buffers ARR so changes to the period apply glitch-free at the next UEV. OC1PE is the Output Compare Preload Enable for channel 1 — it double-buffers CCR1 for glitch-free duty cycle changes. You need both: ARPE for dynamic period changes (e.g., frequency sweep), OC1PE for dynamic duty changes (e.g., LED dimming, motor control). Either can be independently disabled if runtime changes to that parameter are not needed.

**Q2: The counter overflow produces an Update Event (UEV). What else can trigger a UEV, and when would that matter?**

A UEV is also generated by: (1) writing UG=1 in EGR (forced update); (2) a slave-mode reset triggered by an external signal in slave timer mode; (3) a timer in one-pulse mode completing its count. Forced UEV (EGR=UG) is used at init time to load shadow registers immediately. In DMA burst-mode operation, UEV triggers the DMA to reload the CCR values, enabling waveform generation from a pre-computed table without CPU intervention.

**Q3: How would you generate a centre-aligned (phase-correct) PWM instead of edge-aligned?**

Set CMS[1:0] in CR1 to 01, 10, or 11 (centre-aligned mode 1/2/3). In centre-aligned mode the counter counts up to ARR and then down to 0, so the effective period is 2×ARR. The UEV fires at the bottom and the CCR compare can trigger on the way up, down, or both. Centre-aligned PWM has half the ripple current at the same switching frequency as edge-aligned, which is why motor-drive FOC implementations use it.
