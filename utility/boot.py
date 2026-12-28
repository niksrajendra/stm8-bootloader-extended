import argparse
import os
import serial
from time import sleep

REQ_ENTER = bytes((0xde, 0xad, 0xbe, 0xef))
REQ_INFO = bytes((0xde, 0xad, 0xbe, 0xfe))
ACK = bytes((0xaa, 0xbb))
NACK = bytes((0xde, 0xad))
FILE = None


def crc8_update(data, crc):
    crc ^= data
    for _ in range(8):
        if crc & 0x80:
            crc = (crc << 1) ^ 0x07
        else:
            crc <<= 1
    return crc & 0xFF


def read_exact(ser, size, description):
    data = ser.read(size)
    if len(data) != size:
        raise TimeoutError("Timed out waiting for " + description)
    return data


def get_crc(block_size):
    crc = 0
    with open(FILE, "rb") as firmware:
        while True:
            chunk = firmware.read(block_size)
            if not chunk:
                break
            chunk += b"\xff" * (block_size - len(chunk))
            for byte in chunk:
                crc = crc8_update(byte, crc)
    return crc


def bootloader_enter(ser):
    ser.setDTR(True)
    sleep(0.1)
    ser.setDTR(False)
    sleep(0.3)
    ser.reset_input_buffer()
    ser.write(REQ_INFO)
    ser.flush()

    previous_timeout = ser.timeout
    ser.timeout = 0.5
    try:
        response = ser.read(5)
    finally:
        ser.timeout = previous_timeout
    if response and (len(response) != 5 or response[:4] != b"boot"):
        raise ValueError("Invalid bootloader info response: " + response.hex(" "))

    block_size = response[4] if response else 64
    if block_size not in (64, 128):
        raise ValueError("Unsupported bootloader block size: " + str(block_size))
    if response:
        print("Target reports %s-byte blocks" % block_size)
    else:
        print("Target does not support block-size discovery; using legacy 64-byte blocks")
    return block_size


def bootloader_exec(port, baud=115200):
    ser = serial.Serial(
        port,
        baud,
        timeout=2.0,
        write_timeout=0.5,
        inter_byte_timeout=2,
        bytesize=8,
        parity="N",
        stopbits=1,
    )
    try:
        sleep(1)
        block_size = bootloader_enter(ser)

        file_size = os.path.getsize(FILE)
        if file_size == 0:
            print("ERROR: Firmware file is empty")
            return 1

        chunks = (file_size + block_size - 1) // block_size
        if chunks > 255:
            print("ERROR: Firmware requires more than 255 blocks")
            return 1

        crc = get_crc(block_size)
        ser.write(REQ_ENTER + bytes((chunks, crc, crc)))
        ser.flush()
        boot_response = read_exact(ser, 4, "bootloader start response")
        if boot_response != b"boot":
            print("ERROR: Invalid bootloader start response: " + boot_response.hex(" "))
            return 1

        with open(FILE, "rb") as firmware:
            for index in range(chunks):
                chunk = bytearray(firmware.read(block_size))
                if not chunk:
                    raise OSError("Unexpected end of firmware file")
                chunk.extend(b"\xff" * (block_size - len(chunk)))
                if ser.write(chunk) != block_size:
                    print("ERROR: Failed to send block %s" % (index + 1))
                    return 1
                ser.flush()

                block_ack = read_exact(ser, 2, "block acknowledgement")
                if block_ack != ACK:
                    print("ERROR: Target rejected block %s: %s" % (index + 1, block_ack.hex(" ")))
                    return 1
                print("Sent block %s/%s" % (index + 1, chunks))

        final_ack = read_exact(ser, 2, "final firmware validation")
        if final_ack == ACK:
            print("Done")
            return 0
        if final_ack == NACK:
            print("CRC mismatch")
            return 1

        print("Invalid final response: " + final_ack.hex(" "))
        return 1
    finally:
        ser.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="stm8-bootloader update utility")
    parser.add_argument("--port", "-p", default="/dev/ttyUSB0")
    parser.add_argument("--baud", "-b", type=int, default=115200)
    parser.add_argument("file", help="firmware in binary format")
    args = parser.parse_args()
    FILE = args.file

    try:
        raise SystemExit(bootloader_exec(args.port, args.baud))
    except (OSError, ValueError) as error:
        parser.exit(1, "ERROR: %s\n" % error)
