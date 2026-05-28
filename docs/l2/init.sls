include:
  - ip_rule_sh
  - xray_install

l2tp:
  pkg.installed:
    - pkgs:
      - strongswan
      - libpcre2-dev
      - liblua5.1-0

/etc/ipsec.conf:
  file.managed:
    - source: salt://l2/ipsec.conf
    - mode: 644
    - user: root
    - group: root
    - require:
      - pkg: l2tp

file_accel:
  file.recurse:
    - name: /opt/ss5/
    - source: salt://l2/accel_ppp/
    - user: root
    - group: root
    - file_mode: 644
    - dir_mode: 755
    - makedirs: True
    - include_enpty: True

file_ppp:
  file.recurse:
    - name: /opt/ppp/
    - source: salt://l2/ppp/
    - user: root
    - group: root
    - file_mode: 644
    - dir_mode: 755
    - makedirs: True
    - include_enpty: True



accel_install:
  cmd.run:
    - names:
      - dpkg -i /opt/ss5/libssl1.1_1.1.1w-0+deb11u1_amd64.deb
      - dpkg -i /opt/ss5/accel-ppp.deb
      - mkdir -p /etc/ppp
      - rm -f /opt/ss5/*.deb
      - test -f  /opt/ppp/chap-secrets  || (touch /opt/ppp/chap-secrets;ln -sf /opt/ppp/chap-secrets  /etc/ppp/chap-secrets  )
      - chmod +x /opt/ppp/*.local
      - ln -sf /opt/ppp/ip-up.local /etc/ppp/ip-up.local
      - ln -sf /opt/ppp/ip-down.local /etc/ppp/ip-down.local

    - require:
      - pkg: l2tp
      - file: file_accel
      - file: file_ppp


/etc/accel-ppp.conf:
  file.managed:
    - source: salt://l2/accel-ppp-tis.conf
    - mode: 755
    - user: root
    - group: root



/etc/strongswan.conf:
  file.managed:
    - source: salt://l2/strongswan.conf
    - mode: 644
    - user: root
    - group: root
    - require:
      - pkg: l2tp

/etc/ipsec.secrets:
  file.managed:
    - source: salt://l2/ipsec.secrets
    - mode: 600
    - user: root
    - group: root
    - require:
      - pkg: l2tp



/etc/systemd/system/xrayl2tp.service:
  file.managed:
    - source: salt://l2/xrayl2tp.service
    - template: jinja
    - defults:
    - mode: 644
    - user: root
    - group: root


/opt/xray/xrayl2tp:
  file.recurse:
    - source: salt://l2/xrayl2tp
    - file_mode: 644
    - dir_mode: 755
    - user: root
    - group: root

/etc/logrotate.d/xrayl2tp:
  file.managed:
    - source: salt://l2/xrayl2tp_log
    - template: jinja
    - defults:
    - mode: 644
    - user: root
    - group: root

/opt/xray/xrayl2tp.json:
  file.managed:
    - source: salt://l2/xrayl2tp.json
    - template: jinja
    - defults:
    - mode: 644
    - user: root
    - group: root



strongswan-starter_service:
  service.running:
    - name: strongswan-starter
    - enable: True
    - require:
      - pkg: l2tp
      - file: /etc/strongswan.conf
      - file: /etc/ipsec.secrets
    - watch:            ##如果以下状态发生变化，就执行以上内容
      - file: /etc/strongswan.conf
      - file: /etc/ipsec.secrets


accel_service:
  service.running:
    - name: accel-ppp
    - enable: True
    - require:
      - cmd: accel_install
      - file: /etc/accel-ppp.conf
    - watch:            ##如果以下状态发生变化，就执行以上内容
      - file: /etc/accel-ppp.conf


xl2tp_rule_cmd:
  cmd.run:
    - names:
      - iptables -t mangle -L PREROUTING -n |grep -q '172.28.0.0/14' ||iptables -t mangle -A PREROUTING -s 172.28.0.0/14 -j XRAY
      - iptables -t mangle -L XRAY -n |grep '172.28.0.0/14'|egrep -q ' tcp | 6 ' ||iptables -t mangle -A XRAY  -p tcp -j TPROXY -s 172.28.0.0/14 --on-ip 127.0.0.1 --on-port 1000 --tproxy-mark 1
      - iptables -t mangle -L XRAY -n |grep '172.28.0.0/14'|egrep -q ' udp | 17 ' ||iptables -t mangle -A XRAY  -p udp -j TPROXY -s 172.28.0.0/14  --on-ip 127.0.0.1 --on-port 1000 --tproxy-mark 1
      - iptables -L INPUT -n |grep -q 'mark match 0x1' ||iptables -I INPUT -m mark --mark 0x1 -j ACCEPT
      - iptables -L FORWARD -n |grep -q 'mark match 0x1' ||iptables -I FORWARD -m mark --mark 0x1 -j ACCEPT
      - echo alias accel-cmd=\'accel-cmd -H 127.0.0.1 -p 3000 -P CHANGE_ME_CLI_PASSWORD \' >>/root/.bashrc
      - ln -sf  /usr/bin/bash /bin/sh
      - ln -sf /etc/apparmor.d/usr.lib.ipsec.charon /etc/apparmor.d/disable/
      - apparmor_parser -R /etc/apparmor.d/usr.lib.ipsec.charon 2>/dev/null || true
      - systemctl disable --now networkd-dispatcher
      - systemctl daemon-reload
      - systemctl restart strongswan-starter
      - systemctl enable accel-ppp
      - systemctl enable --now xrayl2tp.service
      # - rm -f /etc/supervisor/conf.d/xrayl2tp.conf /opt/xray/xrayl2tp/xrayl2tp.json  ;supervisorctl update xrayl2tp
      - bash /opt/ss5/int_ip_env.sh;source /etc/profile; ip=$WANIP ;sed -i "s/IP_ADDRESS/$ip/g" /etc/ipsec.conf /etc/strongswan.conf
      - bash /opt/ss5/int_ip_env.sh;source /etc/profile; ip=$WANIP ;sed -i "s/0.0.0.0/$ip/g" /etc/accel-ppp.conf
      - grep -q 'GODEBUG=' /etc/profile|| echo 'export GODEBUG=multipathtcp=0' >> /etc/profile
      - systemctl restart strongswan-starter.service
      - systemctl restart accel-ppp
      - echo 'SUBSYSTEM=="net", KERNEL=="ppp*", GOTO="skip_ethtool"' >/etc/udev/rules.d/99-ignore-ppp.rules
      - echo 'LABEL="skip_ethtool"' >>/etc/udev/rules.d/99-ignore-ppp.rules
      - udevadm control --reload-rules
      - udevadm trigger
      - systemctl restart systemd-udevd
    - require:
      - file: /etc/systemd/system/xrayl2tp.service
