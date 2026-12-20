{ config, inputs, pkgs, lib, ... }:

let
  zapretSource = inputs.zapret-discord-youtube.outPath;
  flowseal = inputs.zapret-discord-youtube.inputs.zapret-flowseal.outPath;

  nft = "${pkgs.nftables}/bin/nft";

  zapret2Rules = pkgs.writeText "zapret2.nft" ''
    table inet zapret2 {
      ${config.networking.nftables.tables.zapret2.content}
    }
  '';

  readLines = file:
    lib.filter
      (line: line != "")
      (lib.splitString "\n" (builtins.readFile file));

  hostlists = "${zapretSource}/hostlists";

  ipsetExclude =
    readLines "${hostlists}/ipset-exclude.txt"
    ++ readLines "${hostlists}/ipset-exclude-user.txt";

  hostExclude =
    readLines "${hostlists}/list-exclude.txt"
    ++ readLines "${hostlists}/list-exclude-user.txt";

  generalHosts =
    readLines "${hostlists}/list-general.txt"
    ++ readLines "${hostlists}/list-general-user.txt";

  googleHosts = readLines "${hostlists}/list-google.txt";

  allIPs = readLines "${hostlists}/ipset-all.txt";

  zapret2Alt14 = pkgs.zapret2.overrideAttrs (old: {
    postInstall = (old.postInstall or "") + ''
      install -Dm444 \
        "${flowseal}/bin/ACTIVE_DISCORD_UDP.bin" \
        "$out/share/zapret2/files/fake/ACTIVE_DISCORD_UDP.bin"

      install -Dm444 \
        "${flowseal}/bin/ACTIVE_GAME_UDP.bin" \
        "$out/share/zapret2/files/fake/ACTIVE_GAME_UDP.bin"

      install -Dm444 \
        "${flowseal}/bin/quic_initial_www_google_com_2.bin" \
        "$out/share/zapret2/files/fake/quic_initial_www_google_com_2.bin"

      install -Dm444 \
        "${flowseal}/bin/quic_initial_www_google_com_3.bin" \
        "$out/share/zapret2/files/fake/quic_initial_www_google_com_3.bin"

      install -Dm444 \
        "${flowseal}/bin/stun2.bin" \
        "$out/share/zapret2/files/fake/stun2.bin"

      install -Dm444 \
        "${flowseal}/bin/tls_clienthello_sochi_park.bin" \
        "$out/share/zapret2/files/fake/tls_clienthello_sochi_park.bin"
    '';
  });

in
{
  services.zapret2 = {
    enable = true;
    package = zapret2Alt14;

    firewall = {
      queue = 300;
      configureAutomatically = false;
    };

    profiles = {
      # Шаблон исключения IP
      i = {
        priority = 0;
        ips.exclude = ipsetExclude;
        parameters = [
          "--template=i"
        ];
      };

      # Шаблон исключения доменов
      h = {
        priority = 1;
        hosts.exclude = hostExclude;
        parameters = [
          "--template=h"
          "--import=i"
        ];
      };

      # Domain QUIC
      Domain_Quic = {
        priority = 2;
        hosts.include = generalHosts;
        parameters = [
          "--filter-udp=443"
          "--import=h"
          "--payload=quic_initial"
          "--lua-desync=fake:blob=quic_google2:repeats=6"
          "--lua-desync=fake:blob=quic_google3:repeats=1"
          "--lua-desync=udplen:increment=32:min=1200:max=1300"
        ];
      };

      # Discord Voice
      Discord_Voice = {
        priority = 3;
        parameters = [
          "--filter-udp=19294-19344,50000-50100"
          "--filter-l7=discord,stun"
          "--payload=discord_ip_discovery,stun"
          "--lua-desync=fake:blob=quic_google2:repeats=5"
          "--lua-desync=fake:blob=ACTIVE_DISCORD:repeats=2"
        ];
      };

      # Discord Media
      Discord_Media = {
        priority = 4;
        parameters = [
          "--filter-tcp=2053,2083,2087,2096,8443"
          "--hostlist-domains=discord.media"
          "--payload=tls_client_hello"
          "--lua-desync=fake:blob=fake_default_tls:tls_mod=rnd,dupsid,sni=www.google.com:tcp_seq=-10000:tcp_ack=-66000:ip_id=zero:repeats=7"
          "--lua-desync=multidisorder:pos=1,midsld"
        ];
      };

      # YouTube
      Youtube = {
        priority = 5;
        hosts.include = googleHosts;
        parameters = [
          "--filter-tcp=443"
          "--payload=tls_client_hello"
          "--lua-desync=fake:blob=zero4:tcp_seq=-10000:tcp_ack=-66000:ip_id=zero:repeats=11"
          "--lua-desync=fake:blob=fake_default_tls:tls_mod=rnd,dupsid,sni=www.google.com:tcp_seq=-10000:tcp_ack=-66000:ip_id=zero:repeats=7"
          "--lua-desync=multidisorder:pos=1,sld+2,midsld+2,endhost-3:ip_id=zero"
        ];
      };

      # Domain TLS
      Domain_TLS = {
        priority = 6;
        hosts.include = generalHosts;
        parameters = [
          "--filter-tcp=80,443"
          "--import=h"
          "--payload=tls_client_hello,http_req"
          "--lua-desync=fake:blob=stun2:tcp_seq=-10000:tcp_ack=-66000:repeats=3"
          "--lua-desync=fake:blob=tls_sochi_park:tcp_seq=-10000:tcp_ack=-66000:repeats=6"
          "--lua-desync=multidisorder:pos=1,midsld"
        ];
      };

      # IP QUIC
      IP_Quic = {
        priority = 7;
        ips.include = allIPs;
        parameters = [
          "--filter-udp=443"
          "--import=h"
          "--payload=quic_initial"
          "--lua-desync=fake:blob=quic_google2:repeats=6"
          "--lua-desync=fake:blob=quic_google3:repeats=1"
          "--lua-desync=udplen:increment=32:min=1200:max=1300"
        ];
      };

      # IP TLS
      IP_TLS = {
        priority = 8;
        ips.include = allIPs;
        parameters = [
          "--filter-tcp=80,443,8443"
          "--import=h"
          "--payload=tls_client_hello,http_req"
          "--lua-desync=fake:blob=stun2:tcp_seq=-10000:tcp_ack=-66000:repeats=3"
          "--lua-desync=fake:blob=tls_sochi_park:tcp_seq=-10000:tcp_ack=-66000:repeats=6"
          "--lua-desync=multidisorder:pos=1,midsld"
        ];
      };
    };

    extraOptions = [
      "--blob=ACTIVE_DISCORD:@${flowseal}/bin/ACTIVE_DISCORD_UDP.bin"
      "--blob=ACTIVE_GAME:@${flowseal}/bin/ACTIVE_GAME_UDP.bin"
      "--blob=quic_google2:@${flowseal}/bin/quic_initial_www_google_com_2.bin"
      "--blob=quic_google3:@${flowseal}/bin/quic_initial_www_google_com_3.bin"
      "--blob=stun2:@${flowseal}/bin/stun2.bin"
      "--blob=tls_sochi_park:@${flowseal}/bin/tls_clienthello_sochi_park.bin"
      "--blob=zero4:0x00000000"
    ];
  };

      systemd.services.zapret2-firewall = {
    description = "Zapret2 NFQUEUE firewall rules";

    wantedBy = [ "multi-user.target" ];
    before = [ "nfqws2@default.service" ];

    serviceConfig = {
      Type = "oneshot";
      RemainAfterExit = true;

      ExecStart = "${nft} -f ${zapret2Rules}";
      ExecStop = "${nft} delete table inet zapret2";
    };
  };

    systemd.services."nfqws2@default" = {
    requires = [ "zapret2-firewall.service" ];
    after = [ "zapret2-firewall.service" ];
  };

     networking.nftables.tables.zapret2 = {
    family = "inet";
    
    content = ''
      define DESYNC_MARK = 0x40000000
      define QNUM = 300

      chain post {
        type filter hook postrouting priority -150; policy accept;

        meta mark & $DESYNC_MARK != 0 \
          ct mark set ct mark | $DESYNC_MARK

        meta mark & $DESYNC_MARK == 0 \
          meta l4proto udp \
          udp dport { 443, 19294-19344, 50000-50100 } \
          ct original packets 1-5 \
          queue num $QNUM bypass

        meta mark & $DESYNC_MARK == 0 \
          meta l4proto tcp \
          tcp dport { 80, 443, 2053, 2083, 2087, 2096, 8443 } \
          ct original packets 1-20 \
          queue num $QNUM bypass
      }

      chain input {
        type filter hook input priority -150; policy accept;

        meta l4proto udp \
          udp sport { 443, 19294-19344, 50000-50100 } \
          ct reply packets 1-3 \
          queue num $QNUM bypass

        meta l4proto tcp \
          tcp sport { 80, 443, 2053, 2083, 2087, 2096, 8443 } \
          ct reply packets 1-10 \
          queue num $QNUM bypass
      }

      chain forward {
        type filter hook forward priority -150; policy accept;

        meta l4proto udp \
          udp sport { 443, 19294-19344, 50000-50100 } \
          ct reply packets 1-3 \
          queue num $QNUM bypass

        meta l4proto tcp \
          tcp sport { 80, 443, 2053, 2083, 2087, 2096, 8443 } \
          ct reply packets 1-10 \
          queue num $QNUM bypass
      }
    '';
  }; 
}

