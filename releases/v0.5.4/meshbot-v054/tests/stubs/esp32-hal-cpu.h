#pragma once
static unsigned stubCPU=80;
inline bool setCpuFrequencyMhz(unsigned n){stubCPU=n;return true;}
inline unsigned getCpuFrequencyMhz(){return stubCPU;}
