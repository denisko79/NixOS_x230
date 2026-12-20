{ inputs, pkgs, ... }:

{
  home-manager.users.denis.programs.noctalia = {
    enable = true;
    package = inputs.noctalia.packages.${pkgs.stdenv.hostPlatform.system}.default;
  };
}
