import socket
import threading
 
UDP_LISTEN_IP = "0.0.0.0"
UDP_LISTEN_PORT = 5005
BUFFER_SIZE = 4096
 
running = True
devices = {}  # mac/ip -> (ip, port)
 
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.bind((UDP_LISTEN_IP, UDP_LISTEN_PORT))
sock.settimeout(1.0)
 
print(f"✅ Listening on UDP {UDP_LISTEN_IP}:{UDP_LISTEN_PORT}")
print("Type 'list' to show devices, or 'select <ip>' to pick one.")
print("------------------------------------------------------------")
 
selected_device = None
 
def listener():
    global selected_device
    while running:
        try:
            data, addr = sock.recvfrom(BUFFER_SIZE)
        except socket.timeout:
            continue
        except Exception as e:
            print(f"[!] Socket error: {e}")
            continue
 
        ip, port = addr
        text = data.decode("utf-8", errors="ignore").strip()
        if text.startswith("{") and "\"mac\"" in text:
            # crude extract of MAC from JSON
            mac = text.split("\"mac\":\"")[1].split("\"")[0]
            devices[mac] = addr
            if selected_device is None:
                selected_device = addr
        print(f"\n📨 {ip}:{port} -> {text}")
 
t = threading.Thread(target=listener, daemon=True)
t.start()
 
try:
    while True:
        cmd = input("> ").strip()
        if not cmd:
            continue
        if cmd.lower() in ["exit", "quit"]:
            break
        if cmd.lower() == "list":
            print("📡 Known devices:")
            for mac, (ip, port) in devices.items():
                marker = "<-- selected" if selected_device == (ip, port) else ""
                print(f"  {mac} @ {ip}:{port} {marker}")
            continue
        if cmd.lower().startswith("select "):
            ip = cmd.split()[1]
            found = False
            for mac, (d_ip, port) in devices.items():
                if d_ip == ip:
                    selected_device = (d_ip, port)
                    found = True
                    print(f"✅ Selected {mac} @ {d_ip}:{port}")
            if not found:
                print("❌ Unknown IP.")
            continue
 
        if selected_device:
            sock.sendto(cmd.encode("utf-8"), selected_device)
            print(f"📤 Sent '{cmd}' to {selected_device[0]}:{selected_device[1]}")
        else:
            print("⚠️ No device selected yet. Wait for one to broadcast or use 'select <ip>'.")
except KeyboardInterrupt:
    print("\n🛑 Interrupted by user.")
finally:
    running = False
    t.join(timeout=1.0)
    sock.close()
    print("🔚 Done.")