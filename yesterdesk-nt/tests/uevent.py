#!/usr/bin/env python3
"""uevent.py add|remove /devices/.../ttyUSB0: has the kernel send a uevent in this
network namespace (needs CAP_SYS_ADMIN in it, so a container with its own)."""
import socket, struct, sys
action, path = sys.argv[1:3]
s = socket.socket(socket.AF_NETLINK, socket.SOCK_RAW, 15)
s.bind((0, 0))
event = f"{action}@{path}\0ACTION={action}\0DEVPATH={path}\0SUBSYSTEM=tty\0".encode()
s.sendto(struct.pack("=IHHII", 16 + len(event), 16, 1, 0, 0) + event, (0, 0))  # nlmsghdr: NLM_F_REQUEST
