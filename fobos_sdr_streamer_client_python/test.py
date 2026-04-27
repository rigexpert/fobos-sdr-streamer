################################################################################
#  Test case
#  Usage of fobos_sdr_streamer_client.py module
#  V.T.
#  2026.04.14
################################################################################
import socket
import time
import threading
################################################################################
import fobos_sdr_streamer_client as client
################################################################################

def my_process_samples_i16(samples, count, is_scanning, scan_channel):
    # do your own processing
    print(scan_channel, end = "", flush = True)
    return

def my_process_samples_i8(samples, count, is_scanning, scan_channel):
    # do your own processing
    print(scan_channel, end = "", flush = True)
    return

def my_process_data(data, data_type, data_size):
    
    #print("+", end = "", flush = True)
    
    if data_type == client.DATA_INFO_TXT:
        print(data)
        return;
        
    if (data_type & 0xFFFF0000) == client.DATA_SAMPLES_I16:
        scan_channel = data_type & 0x0000FFFF
        is_scanning = (scan_channel != 0x0000FFFF)
        samples = memoryview(data).cast('h')  # reinterpret data as i16 samples
        count = data_size / 4                 # complex samples (pairs) count
        process_samples_i16(samples, count, is_scanning, scan_channel)
        return;
        
    if (data_type & 0xFFFF0000) == client.DATA_SAMPLES_I8:
        scan_channel = data_type & 0x0000FFFF
        is_scanning = (scan_channel != 0x0000FFFF)
        samples = memoryview(data).cast('b')  # reinterpret data as i8 samples
        count = data_size / 2                 # complex samples (pairs) count
        process_samples_i8(samples, count, is_scanning, scan_channel)
        return;
    
    return

    
if __name__ == "__main__":

    host = '127.0.0.1'
    port = 4545

    print("connecting to %s:%s" % (host, port), end = "", flush = True)
    try:
        while True:
            print(".", end = "", flush = True)
            
            sock = client.fobos_sdr_connect(host, port)
            
            if (sock):
                break
        print("connected")
    except KeyboardInterrupt:
        print("\nStopped by user")
        exit(0)
        
    print(sock)

    thread = threading.Thread(target=client.fobos_sdr_reader, args=(sock, my_process_data,), daemon=True)
    thread.start()
    
    client.fobos_sdr_open(sock)
    
    client.fobos_sdr_add_freq(sock, 100.0E6)
    client.fobos_sdr_add_freq(sock, 110.0E6)
    client.fobos_sdr_add_freq(sock, 120.0E6)
    client.fobos_sdr_add_freq(sock, 130.0E6)
    client.fobos_sdr_start_scan(sock)
    
    client.fobos_sdr_start(sock)


    for i in range(10):
        time.sleep(1)

    client.fobos_sdr_stop_scan(sock)
    client.fobos_sdr_stop(sock)
    client.fobos_sdr_close(sock)

    sock.close();    

    thread.join()    