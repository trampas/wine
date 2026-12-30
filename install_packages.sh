packages=(
    "libxcomposite-dev"
    "libwayland-dev"
    "ocl-icd-opencl-dev"
    "libpcap0.8-dev"
    "libcapi20-dev"
    "libcups2-dev"
    "libfontconfig1-dev"
    "libkrb5-dev"
    "libwbclient-dev"
    "libsmbclient-dev"
    "libvulkan-dev"
)

echo "| Package | Result | Reason |"
echo "|---|---|---|"

for pkg in "${packages[@]}"; do
    if [[ "$pkg" == "libpcap0.8-dev" ]]; then
        if sudo apt-get install -y "$pkg" > /tmp/apt_out 2>&1; then
             echo "| $pkg (amd64) | Installed | Successfully installed (i386 skipped) |"
        else
             reason=$(grep "E: " /tmp/apt_out | tail -n 1)
             echo "| $pkg (amd64) | Failed | $reason |"
        fi
        continue
    fi

    if apt-cache show "$pkg:i386" >/dev/null 2>&1; then
        if sudo apt-get install -y "$pkg" "$pkg:i386" > /tmp/apt_out 2>&1; then
            echo "| $pkg (amd64+i386) | Installed | Successfully installed |"
        else
            reason=$(grep "E: " /tmp/apt_out | tail -n 1)
            [ -z "$reason" ] && reason="Failed to install"
            echo "| $pkg (amd64+i386) | Failed | $reason |"
        fi
    else
        if sudo apt-get install -y "$pkg" > /tmp/apt_out 2>&1; then
             echo "| $pkg (amd64) | Installed | Successfully installed (i386 unavailable) |"
        else
             reason=$(grep "E: " /tmp/apt_out | tail -n 1)
             echo "| $pkg (amd64) | Failed | $reason |"
        fi
    fi
done
