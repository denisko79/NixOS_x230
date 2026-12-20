{ pkgs, ... }:

{
  environment.systemPackages = with pkgs; [
    git
    vim
    nano
    curl
    wget
    htop
    tmux
    tree
    pciutils
    usbutils
    btrfs-progs
    fastfetch
    upower
    btop
    htop
    mc
    firefox
    fuzzel
  ];
}
