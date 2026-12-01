#!/system/bin/sh
# post-fs-data: runs before SurfaceFlinger starts.
# Enable 4GB swap on /data/swapfile to reduce lowmemorykiller kills.
# The swap file is created by install.sh or manually with:
#   fallocate -l 4G /data/swapfile && chmod 600 /data/swapfile && mkswap /data/swapfile
if [ -f /data/swapfile ]; then
    swapon /data/swapfile 2>/dev/null
fi
