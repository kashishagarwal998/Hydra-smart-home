import cv2
import os
import time
import serial
from deepface import DeepFace


SERIAL_PORT = "COM5"   
BAUD_RATE = 9600
AUTHORIZED_FOLDER = r"C:\Users\VAIBHAV NEGI\OneDrive\Desktop\folder\pythonnew\opencv\known_frames"  


print("Connecting to ESP32...")
ser = serial.Serial(SERIAL_PORT, BAUD_RATE, timeout=1)
time.sleep(2)
print("✅ Connected to ESP32")

 
authorized_faces = []
print("Loading authorized persons...")

for file in os.listdir(AUTHORIZED_FOLDER):
    if file.endswith(('.jpg', '.jpeg', '.png')):
        path = os.path.join(AUTHORIZED_FOLDER, file)
        name = os.path.splitext(file)[0]
        authorized_faces.append({"name": name, "path": path})
        print(f"✔ Loaded: {name}")

if not authorized_faces:
    print("⚠ No authorized faces found in folder!")
    exit()


cam = cv2.VideoCapture(0)
print("🎥 Webcam started...")
last_open_time = 0

while True:
    ret, frame = cam.read()
    if not ret:
        print("Camera Error")
        break

    cv2.imshow("Face Recognition", frame)

    
    if time.time() - last_open_time > 6:  
        try:
            for person in authorized_faces:
                result = DeepFace.verify(frame, person["path"], enforce_detection=False)
                if result["verified"]:
                    print(f"✅ Authorized: {person['name']} detected!")
                    ser.write(b'OPEN\n')
                    time.sleep(5)   
                    ser.write(b'CLOSE\n')
                    last_open_time = time.time()
                    break  
            else:
                print("❌ No authorized face detected.")
        except Exception as e:
            print("Error:", e)

    
    if cv2.waitKey(1) & 0xFF == ord('q'):
        break

cam.release()
cv2.destroyAllWindows()
ser.close()
print("Program ended.")
