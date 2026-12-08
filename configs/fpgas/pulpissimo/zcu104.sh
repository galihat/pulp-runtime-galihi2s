#!/bin/bash -e

export PULPRT_TARGET=pulpissimo
export PULPRUN_TARGET=pulpissimo

if [  -n "${ZSH_VERSION:-}" ]; then 
    DIR="$(readlink -f -- "${(%):-%x}")"
    scriptDir="$(dirname $DIR)"
else

    scriptDir="$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")"

fi

source $scriptDir/../../common.sh

export PULPRUN_PLATFORM=fpga

#ZCU104: SoC 20 MHz, periph 22.5792 MHz (= MCLK I2S, 512 x 44.1 kHz; dulu 10 MHz)
export PULPRT_CONFIG_CFLAGS='-DARCHI_FPGA_PER_FREQUENCY=22579200 -DARCHI_FPGA_SOC_FREQUENCY=20000000'

export io=uart
