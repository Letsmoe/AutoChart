# shellcheck shell=bash
# Shared by the device scripts: requires an explicit serial and refuses anything that is not a Quest.
# Source it with the serial as the first argument; it defines questAdb.

questSerial="${1:-}"
if [ -z "$questSerial" ]; then
    echo "usage: $0 <serial>   (the serial of your Quest as listed by 'adb devices')" >&2
    exit 2
fi

adbProgram="$(command -v adb || true)"
if [ -z "$adbProgram" ]; then
    adbProgram="$HOME/Android/Sdk/platform-tools/adb"
fi

questAdb() {
    "$adbProgram" -s "$questSerial" "$@"
}

if [ "$("$adbProgram" devices | awk -v serial="$questSerial" '$1 == serial { print $2 }')" != "device" ]; then
    echo "No authorised device with serial $questSerial. Check 'adb devices' and the prompt inside the headset." >&2
    exit 1
fi

questManufacturer="$(questAdb shell getprop ro.product.manufacturer | tr -d '\r')"
questModel="$(questAdb shell getprop ro.product.model | tr -d '\r')"
if [[ ! "$questManufacturer" =~ ^(Oculus|Meta)$ ]] || [[ "$questModel" != *Quest* ]]; then
    echo "Refusing: $questSerial is a '$questManufacturer $questModel', not a Quest." >&2
    exit 1
fi
echo "Using $questManufacturer $questModel ($questSerial)"
