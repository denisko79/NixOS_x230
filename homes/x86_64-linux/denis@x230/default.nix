{ pkgs, ... }:

{
  home.username = "denis";
  home.homeDirectory = "/home/denis";

  # Niri config is managed manually.
  # Do not let Home Manager overwrite ~/.config/niri/config.kdl.

  home.stateVersion = "26.11";

  programs.home-manager.enable = true;
}

