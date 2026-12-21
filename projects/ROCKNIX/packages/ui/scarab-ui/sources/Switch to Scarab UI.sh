#!/bin/bash
# Switch active ScarabOS frontend back to Scarab Amolith AMOLED UI
/usr/bin/scarab-hwctl frontend scarab
systemctl restart essway.service 2>/dev/null || systemctl restart emustation.service 2>/dev/null || true
