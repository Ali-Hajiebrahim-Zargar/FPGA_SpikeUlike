param(
    [string]$Repo = (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)),
    [string]$VivadoBin = 'C:\Xilinx\2025.1\Vivado\bin'
)
$ErrorActionPreference = 'Stop'
$Work = 'C:\p2sim_' + (Get-Date -Format 'MMdd_HHmmss_fff')
$P = Join-Path $Repo 'Vivado/current_timestamp_v3'
$Sources = @(
    'waveform_ddr_pkg','waveform_descriptor_manager','waveform_ddr_controller','waveform_axi_read_engine',
    'waveform_sample_unpacker','waveform_prefetch_bank','waveform_prefetch_32ch','waveform_lifecycle_controller',
    'waveform_ddr_subsystem','waveform_ddr_lifecycle_subsystem','dac_ddr_sample_interface','dac_ddr_sample_interface_32ch',
    'dac_sample_source_selector','dac8568_waveform_memory','dac8568_frame_builder','dac8568_spi_master',
    'dac8568_init_controller','dac8568_channel_scheduler_phase2','dac8568_playback_core_phase2','dac8568_playback_32ch_phase2',
    'waveform_playback_progress','waveform_playback_progress_32ch','dac8568_playback_managed_32ch_phase2',
    'waveform_atomic_start_controller','waveform_dac_subsystem_phase2','axis_cmd_packet_router','phase2_dac_board'
)
$Tests = [ordered]@{
    'tb_waveform_playback_progress' = 'WAVEFORM_PLAYBACK_PROGRESS_TEST_PASS'
    'tb_waveform_ddr_32ch_integration' = 'WAVEFORM_DDR_32CH_INTEGRATION_TEST_PASS'
    'tb_waveform_atomic_start_controller' = 'ATOMIC_START_CONTROLLER_TEST_PASS'
    'tb_dac_atomic_start_integration' = 'ATOMIC_START_REAL_DATAPATH_TEST_PASS'
    'tb_waveform_dac_subsystem_phase2' = 'INTEGRATED_DAC_SUBSYSTEM_TEST_PASS'
    'tb_axis_cmd_packet_router' = 'TB_PASS_ROUTER: legacy v1, Spike v2 422 bytes, invalid v2 route'
    'tb_phase2_dac_board' = 'PHASE2_BOARD_TEST_PASS'
}
function Run-Tool([string]$Tool,[string[]]$Arguments) {
    & (Join-Path $VivadoBin "$Tool.bat") @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Tool failed: $LASTEXITCODE" }
}
New-Item -ItemType Directory -Path $Work | Out-Null
Push-Location $Work
try {
    $CompileArgs = @('--2008')
    foreach ($Name in $Sources) { $CompileArgs += Join-Path $P "src/$Name.vhd" }
    foreach ($Name in $Tests.Keys) { $CompileArgs += Join-Path $P "sim/$Name.vhd" }
    Run-Tool 'xvhdl' $CompileArgs
    foreach ($Name in $Tests.Keys) {
        Run-Tool 'xelab' @($Name,'-s',$Name)
        $Log = "$Name.log"
        if ($Name -eq 'tb_axis_cmd_packet_router') {
            # The router reports PASS but does not call finish. Relative path avoids Tcl backslash interpretation.
            @('run 21 us','quit') | Set-Content -LiteralPath 'router_finite.tcl' -Encoding ASCII
            Run-Tool 'xsim' @($Name,'-tclbatch','router_finite.tcl','-log',$Log)
        } else {
            Run-Tool 'xsim' @($Name,'-runall','-log',$Log)
        }
        $Text = Get-Content -LiteralPath $Log -Raw
        if ($Text -match '(?im)^\s*(ERROR|FAILURE|FATAL):' -or $Text -notmatch ('(?m)^Note:\s*'+[regex]::Escape($Tests[$Name]))) { throw "Simulation failed: $Name" }
        Write-Host "SIM_PASS=$Name"
    }
    Write-Host 'ALL_SEVEN_RTL_SIMULATIONS: PASS'
    Write-Host "SIMULATION_LOG_DIRECTORY=$Work"
} finally { Pop-Location }
