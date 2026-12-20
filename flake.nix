{
  description = "NixOS configuration for ThinkPad X230";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

    snowfall-lib = {
      url = "github:snowfallorg/lib";
      inputs.nixpkgs.follows = "nixpkgs";
    };

    home-manager = {
      url = "github:nix-community/home-manager";
      inputs.nixpkgs.follows = "nixpkgs";
    };

    noctalia = {
      url = "github:noctalia-dev/noctalia";
      inputs.nixpkgs.follows = "nixpkgs";
    };

    lamco-rdp-server.url =
     "https://github.com/lamco-admin/lamco-rdp-server/releases/download/v1.4.6/lamco-rdp-server-nix-1.4.6.tar.gz";

    zapret-discord-youtube = {
      url = "github:kartavkun/zapret-discord-youtube/v2.0.1";
      inputs.nixpkgs.follows = "nixpkgs";
    };
  };

  outputs = inputs:
    inputs.snowfall-lib.mkFlake {
      inherit inputs;
      src = ./.;
    };
}
