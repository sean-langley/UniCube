include $(TOPDIR)/rules.mk

PKG_NAME:=unicube
PKG_VERSION:=0.3.34
PKG_RELEASE:=3
PKG_LICENSE:=GPL-2.0-or-later
PKG_LICENSE_FILES:=LICENSE
PKG_BUILD_DIR:=$(BUILD_DIR)/$(PKG_NAME)-$(PKG_VERSION)

include $(INCLUDE_DIR)/package.mk

define Package/unicube
  SECTION:=net
  CATEGORY:=Network
  TITLE:=UniCube native AirCube inform agent
  DEPENDS:=+hostapd-utils +libgcc +libmbedtls +libjson-c +zlib
endef

define Package/unicube/description
  Experimental UniFi inform, in-band enrollment, system telemetry and status LED.
endef

define Package/unicube/conffiles
/etc/config/unicube
endef

define Build/Prepare
	$(INSTALL_DIR) $(PKG_BUILD_DIR)/src
	$(CP) ../src/* $(PKG_BUILD_DIR)/src/
	$(CP) ../Makefile ../LICENSE $(PKG_BUILD_DIR)/
endef

define Build/Compile
	$(MAKE) -C $(PKG_BUILD_DIR) $(TARGET_CONFIGURE_OPTS) \
		CFLAGS="$(TARGET_CFLAGS) -ffunction-sections -fdata-sections" \
		LDFLAGS="$(TARGET_LDFLAGS) -Wl,--gc-sections"
endef

define Package/unicube/install
	$(INSTALL_DIR) $(1)/usr/sbin $(1)/etc/config $(1)/etc/init.d $(1)/etc/uci-defaults $(1)/lib/upgrade/keep.d $(1)/usr/libexec/unicube-lab
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/unicube $(1)/usr/sbin/unicube
	$(INSTALL_CONF) ./files/unicube.config $(1)/etc/config/unicube
	$(INSTALL_DATA) ./files/keep-unicube $(1)/lib/upgrade/keep.d/unicube
	$(INSTALL_BIN) ./files/aircube-ac-wan-off.defaults $(1)/etc/uci-defaults/99-unicube-aircube-ac-wan-off
	$(INSTALL_BIN) ./files/unicube-aircube-memory.init $(1)/etc/init.d/unicube-aircube-memory
	$(INSTALL_BIN) ./files/unicube.init $(1)/etc/init.d/unicube
	$(INSTALL_BIN) ./files/unicube-vlan-guards.init $(1)/etc/init.d/unicube-vlan-guards
	$(INSTALL_BIN) ./files/unicube-isolation.init $(1)/etc/init.d/unicube-isolation
	$(INSTALL_BIN) ./files/unicube-steering.init $(1)/etc/init.d/unicube-steering
	$(INSTALL_BIN) ./files/unicube-options-replay.init $(1)/etc/init.d/unicube-options-replay
	$(INSTALL_BIN) ./files/unicube-port-profiles.init $(1)/etc/init.d/unicube-port-profiles

	$(INSTALL_BIN) ../lab/unicube-isolated-wlan.init $(1)/etc/init.d/unicube-isolated-wlan
	$(INSTALL_BIN) ../lab/isolated-wlan.sh ../lab/managed-wlan.sh ../lab/restore-isolated-wlan.sh ../lab/wlan-state.sh $(1)/usr/libexec/unicube-lab/
	$(INSTALL_BIN) ../lab/native-wlan.sh ../lab/native-add-wlan.sh ../lab/native-dual-wlan.sh ../lab/second-security.sh ../lab/wlan-bridge.sh ../lab/attest-five-wlans.sh ../lab/management-dispatch.sh ../lab/management-rollback.sh ../lab/vlan99-trial.sh ../lab/port-profiles.sh ../lab/radio40-trial.sh ../lab/power12-trial.sh ../lab/channel44-trial.sh ../lab/channel6-trial.sh ../lab/radio5-apply.sh ../lab/wlan-edit-apply.sh ../lab/wlan-isolation-rules.sh ../lab/wlan-steering.sh ../lab/lock-ap-live.sh ../lab/lock-ap-state.sh $(1)/usr/libexec/unicube-lab/
endef

$(eval $(call BuildPackage,unicube))
