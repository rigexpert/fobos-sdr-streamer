################################################################################
#  The very basic module to deal with Fobos SDR Streamer Server
#  Client side
#  Python 3.x implementation
#  V.T.
#  2026.04.14
################################################################################
import socket
import struct

HDR_MAGIC           = 0x12B13CAA
CMD_OPEN            = 0xCE000000
CMD_CLOSE           = 0xCE000001
CMD_START           = 0xCE000010
CMD_STOP            = 0xCE000011
CMD_SET_FREQ        = 0xCE000201
CMD_SET_SAMPLERATE  = 0xCE000202
CMD_SET_LNA         = 0xCE000203
CMD_SET_VGA         = 0xCE000204
CMD_SET_DIRECT      = 0xCE000205
CMD_SET_CLK         = 0xCE000206
CMD_SET_AUTOBW      = 0xCE000207
CMD_SET_GPO         = 0xCE000208
CMD_ADD_FREQ        = 0xCE000301
CMD_START_SCAN      = 0xCE000302
CMD_STOP_SCAN       = 0xCE000303
DATA_INFO_TXT       = 0xA0000000
DATA_SAMPLES_I16    = 0xB0160000
DATA_SAMPLES_I8     = 0xB0080000

def fobos_sdr_connect(host, port):
    client = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    try:
        client.connect((host, port));
        print("ok")
        return client;
    except:
        client.close();
        return 0

def sock_recv(sock, size):
    data = b''
    while len(data) < size:
        chunk = sock.recv(size - len(data))
        if not chunk:
            return 0
        data += chunk
    return data
    
def wait_header(sock, is_sync):
    if is_sync:
        data = sock_recv(sock, 4)
        if not data:
            return False
        if (data[0] + (data[1] << 8) + (data[2] << 16) + (data[3] << 24)) == HDR_MAGIC:
            return True;
  
    while True:
        data = sock.recv(1)
        if not data:
            return False
        if data[0] != (HDR_MAGIC & 0xFF):
            continue
        data = sock.recv(1)
        if not data:
            return False
        if data[0] != ((HDR_MAGIC >> 8) & 0xFF):
            continue
        data = sock.recv(1)
        if not data:
            return False
        if data[0] != ((HDR_MAGIC >> 16) & 0xFF):
            continue
        data = sock.recv(1)
        if not data:
            return False
        if data[0] != ((HDR_MAGIC >> 24) & 0xFF):
            continue
        return True

def read_header(sock):
    data = sock_recv(sock, 12);
    if not data:
        return False, 0, 0, 0;
    counter = data[0] + (data[1] << 8) + (data[2] << 16) + (data[3] << 24)
    data_type = data[4] + (data[5] << 8) + (data[6] << 16) + (data[7] << 24)
    data_size = data[8] + (data[9] << 8) + (data[10] << 16) + (data[11] << 24)
    return True, counter, data_type, data_size;


def fobos_sdr_reader(sock, process_data):
    is_sync = False
    try:
        while True: # main loop
            if wait_header(sock, is_sync):
                is_sync = True;
                result, counter, data_type, data_size = read_header(sock)
                if not result:
                    break
                data = sock_recv(sock, data_size)
                if not data:
                    break
                if process_data:
                    process_data(data, data_type, data_size)
            else:
                break;
    except OSError:
        print("fobos_sdr_reader done")

def send_command(sock, command, param):
    data = struct.pack('<IId', HDR_MAGIC, command, param);
    sock.sendall(data)

def fobos_sdr_open(sock):
    send_command(sock, CMD_OPEN, 0.0)

def fobos_sdr_close(sock):
    send_command(sock, CMD_CLOSE, 0.0)

def fobos_sdr_start(sock):
    send_command(sock, CMD_START, 0.0)
    
def fobos_sdr_stop(sock):
    send_command(sock, CMD_STOP, 0.0)

def fobos_sdr_set_freq(sock, value):
    send_command(sock, CMD_SET_FREQ, value)

def fobos_sdr_set_samplerate(sock, value):
    send_command(sock, CMD_SET_SAMPLERATE, value)

def fobos_sdr_set_lna(sock, value):
    send_command(sock, CMD_SET_LNA, value)

def fobos_sdr_set_vga(sock, value):
    send_command(sock, CMD_SET_VGA, value)

def fobos_sdr_set_direct(sock, value):
    send_command(sock, CMD_SET_DIRECT, value)
    
def fobos_sdr_set_autobw(sock, value):
    send_command(sock, CMD_SET_AUTOBW, value)

def fobos_sdr_set_gpo(sock, value):
    send_command(sock, CMD_SET_GPO, value)

def fobos_sdr_add_freq(sock, value):
    send_command(sock, CMD_ADD_FREQ, value)
    
def fobos_sdr_start_scan(sock):
    send_command(sock, CMD_START_SCAN, 0.0)    
    
def fobos_sdr_stop_scan(sock):
    send_command(sock, CMD_STOP_SCAN, 0.0)    
    
    
    
    


        
        
    
    
    
    
    
    
    
    