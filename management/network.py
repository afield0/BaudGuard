"""Validate the editable part of an Ethernet profile."""
import ipaddress

PORTAL = dict(mode="dhcp", address="", prefix=24, router="", forward=False, discovery=False)
DEFAULT = dict(PORTAL, vlan=0, mtu=1500)


def profile(values):
    if type(values) is not dict or values.keys() != PORTAL.keys():
        raise ValueError("Incomplete network settings")
    if type(values["forward"]) is not bool:
        raise ValueError("Choose whether to enable the LTE gateway")
    if type(values["discovery"]) is not bool:
        raise ValueError("Choose whether to listen for switch advertisements")
    result = dict(PORTAL,forward=values["forward"],discovery=values["discovery"])
    if values["mode"] == "dhcp":
        return result
    if values["mode"] != "static" or type(values["prefix"]) is not int or not 1 <= values["prefix"] <= 30:
        raise ValueError("Choose DHCP or a static prefix from 1 to 30")
    def unicast(text):
        if type(text) is not str:
            raise ValueError("Enter an IPv4 address")
        addr = ipaddress.IPv4Address(text)
        if addr.is_loopback or addr.is_multicast or addr.is_reserved or not addr.packed[0]:
            raise ValueError("Use a unicast address")
        return addr
    ip = unicast(values["address"])
    net = ipaddress.IPv4Network((ip,values["prefix"]),strict=False)
    if ip in (net.network_address,net.broadcast_address):
        raise ValueError("Choose a host address in the subnet")
    if values["router"] != "":
        gw = unicast(values["router"])
        if gw not in net or gw in (ip,net.network_address,net.broadcast_address):
            raise ValueError("Default gateway must be another host in the subnet")
    return values.copy()
