# Future enhancements

Ordered roughly by research value.

1. **Physical testbed.** Two IED-class boards (e.g. ARM Cortex-A72/A76, Raspberry Pi 4/5) on a managed switch, PTP-synchronised,
   to measure one-way transfer time on real Ethernet and compare with the KIT Raspberry Pi 5 results.
2. **Real-time platform.** PREEMPT_RT kernel, isolated cores (`isolcpus`, `nohz_full`), IRQ affinity, to test whether 100 %
   3 ms compliance is reachable when OS scheduling is controlled.
3. **Group keying.** A PQC-authenticated, GDOI-style key distribution centre (IEC 62351-9) for multicast subscribers, with key
   rollover and publisher-restart handling.
4. **Smaller and alternative parameter sets.** ML-KEM-512, ML-DSA-44, FN-DSA (FALCON-512, signatures ≤ 666 B fit in one frame),
   SLH-DSA for long-term identity keys.
5. **Byte-exact IEC 62351-6 extension** and interoperability tests with commercial IEDs and test sets.
6. **More traffic types.** Sampled Values (4 kHz streams, tighter budget) and routable R-GOOSE (IEC 61850-90-5).
7. **Embedded crypto backends.** Compare liboqs reference/clean builds with AVX2 builds, and hardware AES/SHA engines.
8. **Statistical rigour.** More trials across several machines, bootstrap confidence intervals, and long soak tests (24 h+).
9. **Formal analysis.** Model the handshake in Tamarin or ProVerif.
10. **Dashboard.** Authentication on the live API, comparison of uploaded `results.json` files from different machines.
