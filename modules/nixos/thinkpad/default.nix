{ ... }:

{
  services.thermald.enable = true;

  powerManagement = {
    enable = true;
    cpuFreqGovernor = "schedutil";
  };

  services.upower.enable = true;
}
