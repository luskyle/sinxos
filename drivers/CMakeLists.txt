if(CONFIG_BCMGENET_MDIO OR CONFIG_MII_PHY_LINK OR CONFIG_NET_LOOPBACK)
  sinxos_add_library(drivers)
endif()

if(CONFIG_BCMGENET_MDIO)
  if(NOT CONFIG_ARCH_ARM64)
    message(FATAL_ERROR "BCMGENET_MDIO currently requires ARM64")
  endif()
  target_sources(drivers PRIVATE net/mdio/bcmgenet_mdio.c)
endif()

if(CONFIG_MII_PHY_LINK)
  target_sources(drivers PRIVATE net/phy/mii_link.c)
endif()

if(CONFIG_NET_LOOPBACK)
  target_sources(drivers PRIVATE net/loopback.c)
endif()
