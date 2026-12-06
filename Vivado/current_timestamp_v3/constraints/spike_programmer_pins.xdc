# SPIKE programmer external pins
# Updated after disabling unused GEM1 and IIC1 EMIO interfaces
# Target I/O standard: LVCMOS18

set_property -dict {PACKAGE_PIN AA11 IOSTANDARD LVCMOS18} [get_ports SPIKE_CHIP_CLK]
set_property -dict {PACKAGE_PIN AD12 IOSTANDARD LVCMOS18} [get_ports SPIKE_CHIP_DATA]
set_property -dict {PACKAGE_PIN AC12 IOSTANDARD LVCMOS18} [get_ports SPIKE_CHIP_LATCH]
set_property -dict {PACKAGE_PIN Y9 IOSTANDARD LVCMOS18} [get_ports SPIKE_CHIP_ENABLE]
set_property -dict {PACKAGE_PIN L7 IOSTANDARD LVCMOS18} [get_ports SPIKE_CHIP_Q]
set_property -dict {PACKAGE_PIN P9 IOSTANDARD LVCMOS18} [get_ports SPIKE_SUCCESS_LED]

# Constant-high external control outputs (Enclustra IOB, 1.8 V).
set_property -dict {PACKAGE_PIN AF10 IOSTANDARD LVCMOS18} [get_ports en_aer]
set_property -dict {PACKAGE_PIN AG10 IOSTANDARD LVCMOS18} [get_ports en_taxel]
set_property -dict {PACKAGE_PIN W10 IOSTANDARD LVCMOS18} [get_ports power_up_bias_gen]

# ASIC debug inputs: index 0 corresponds to dbg_dig_buf<1>.
set_property -dict {PACKAGE_PIN AC11 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[0]}]
set_property -dict {PACKAGE_PIN W11 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[1]}]
set_property -dict {PACKAGE_PIN AG13 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[2]}]
set_property -dict {PACKAGE_PIN AE15 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[3]}]
set_property -dict {PACKAGE_PIN Y14 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[4]}]
set_property -dict {PACKAGE_PIN AB15 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[5]}]
set_property -dict {PACKAGE_PIN Y13 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[6]}]
set_property -dict {PACKAGE_PIN AE14 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[7]}]
set_property -dict {PACKAGE_PIN AH13 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[8]}]
set_property -dict {PACKAGE_PIN AB14 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[9]}]
set_property -dict {PACKAGE_PIN W14 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[10]}]
set_property -dict {PACKAGE_PIN AE13 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[11]}]
set_property -dict {PACKAGE_PIN W13 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[12]}]
set_property -dict {PACKAGE_PIN W12 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[13]}]
set_property -dict {PACKAGE_PIN Y12 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[14]}]
set_property -dict {PACKAGE_PIN AB11 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[15]}]
set_property -dict {PACKAGE_PIN AA12 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[16]}]
set_property -dict {PACKAGE_PIN AF13 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[17]}]
set_property -dict {PACKAGE_PIN AH14 IOSTANDARD LVCMOS18} [get_ports {DBG_DIG_BUF[18]}]
