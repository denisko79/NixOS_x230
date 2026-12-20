
{ pkgs, config, inputs, ... }:

{
  imports = [
    ./hardware-configuration.nix
    inputs.lamco-rdp-server.nixosModules.default
  ];

  boot.loader.systemd-boot.enable = true;
  boot.loader.efi.canTouchEfiVariables = true;

  programs.nix-ld = {
    enable = true;

    libraries = with pkgs; [
      fontconfig
      freetype
      alsa-lib
      stdenv.cc.cc.lib
    ];
  };

  programs.lamco-rdp-server = {
    enable = true;
    autoStart = true;
    openFirewall = true;
  };

  system.stateVersion = "26.05";
}

