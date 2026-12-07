package main

import (
	"bufio"
	"encoding/json"
	"flag"
	"fmt"
	"log"
	"os"
	"strings"
	"time"

	mqtt "github.com/eclipse/paho.mqtt.golang"
)

type OutboundSMSPayload struct {
	ID        string `json:"id"`
	Phone     string `json:"phone"`
	Message   string `json:"message"`
	Priority  string `json:"priority"`
	CreatedAt string `json:"createdAt"`
}

type CommandPayload struct {
	Command string `json:"command"`
	AT      string `json:"at,omitempty"`
}

func main() {
	brokerFlag := flag.String("broker", "tcp://127.0.0.1:1883", "MQTT Broker Address e.g. tcp://192.168.0.101:1883")
	userFlag := flag.String("user", "gateway_user", "MQTT Username")
	passFlag := flag.String("pass", "gateway_pass", "MQTT Password")
	flag.Parse()

	opts := mqtt.NewClientOptions()
	opts.AddBroker(*brokerFlag)
	opts.SetClientID("go-gateway-cli-" + fmt.Sprintf("%d", time.Now().Unix()))
	if *userFlag != "" {
		opts.SetUsername(*userFlag)
		opts.SetPassword(*passFlag)
	}

	opts.SetDefaultPublishHandler(func(client mqtt.Client, msg mqtt.Message) {
		fmt.Printf("\n[RECEIVED] Topic: %s | Payload: %s\n> ", msg.Topic(), string(msg.Payload()))
	})

	opts.OnConnect = func(client mqtt.Client) {
		fmt.Printf(" Connected to MQTT Broker [%s]\n", *brokerFlag)
		
		// Subscribe to wildcard "#" topic to receive all gateway publications
		token := client.Subscribe("#", 0, func(client mqtt.Client, msg mqtt.Message) {
			topic := msg.Topic()
			payload := string(msg.Payload())

			switch {
			case strings.HasPrefix(topic, "sms/incoming"):
				fmt.Printf("\n 📬 [INCOMING SMS] %s\n> ", payload)
			case strings.HasPrefix(topic, "sms/status"):
				fmt.Printf("\n 📊 [SMS STATUS] %s\n> ", payload)
			case strings.HasPrefix(topic, "gateway/status"):
				fmt.Printf("\n 💓 [GATEWAY STATUS] %s\n> ", payload)
			case strings.HasPrefix(topic, "gateway/metrics"):
				fmt.Printf("\n 📈 [METRICS] %s\n> ", payload)
			case strings.HasPrefix(topic, "gateway/events"):
				fmt.Printf("\n ⚡ [EVENT] %s\n> ", payload)
			default:
				fmt.Printf("\n [%s] %s\n> ", topic, payload)
			}
		})
		token.Wait()
		if err := token.Error(); err != nil {
			fmt.Printf(" Subscription Error: %v\n", err)
		} else {
			fmt.Println(" Subscribed to all gateway MQTT topics (#)")
		}
	}

	opts.OnConnectionLost = func(client mqtt.Client, err error) {
		fmt.Printf("\n Connection Lost: %v\n> ", err)
	}

	client := mqtt.NewClient(opts)
	if token := client.Connect(); token.Wait() && token.Error() != nil {
		log.Fatalf("Failed to connect to MQTT broker: %v", token.Error())
	}

	printBanner()

	scanner := bufio.NewScanner(os.Stdin)
	fmt.Print("> ")

	for scanner.Scan() {
		line := strings.TrimSpace(scanner.Text())
		if line == "" {
			fmt.Print("> ")
			continue
		}

		parts := strings.SplitN(line, " ", 3)
		cmd := strings.ToLower(parts[0])

		switch cmd {
		case "send":
			if len(parts) < 3 {
				fmt.Println(" Usage: send <phone> <message>")
				fmt.Println(" Example: send +254712345678 Hello World!")
			} else {
				phone := parts[1]
				msgText := parts[2]
				smsID := fmt.Sprintf("sms-%d", time.Now().Unix())

				payload := OutboundSMSPayload{
					ID:        smsID,
					Phone:     phone,
					Message:   msgText,
					Priority:  "normal",
					CreatedAt: time.Now().Format(time.RFC3339),
				}

				data, _ := json.Marshal(payload)
				token := client.Publish("sms/send", 0, false, data)
				token.Wait()

				fmt.Printf(" Published SMS Send Request [%s] to %s\n", smsID, phone)
			}

		case "at":
			if len(parts) < 2 {
				fmt.Println(" Usage: at <AT_COMMAND>")
				fmt.Println(" Example: at AT+CSQ")
			} else {
				atCmd := strings.Join(parts[1:], " ")
				cmdPayload := CommandPayload{
					Command: "send_at",
					AT:      atCmd,
				}

				data, _ := json.Marshal(cmdPayload)
				token := client.Publish("gateway/commands", 0, false, data)
				token.Wait()

				fmt.Printf(" Sent AT Command: %s\n", atCmd)
			}

		case "reboot":
			cmdPayload := CommandPayload{Command: "reboot"}
			data, _ := json.Marshal(cmdPayload)
			token := client.Publish("gateway/commands", 0, false, data)
			token.Wait()
			fmt.Println(" Sent Reboot command to ESP32 Gateway.")

		case "clear":
			cmdPayload := CommandPayload{Command: "clear_queue"}
			data, _ := json.Marshal(cmdPayload)
			token := client.Publish("gateway/commands", 0, false, data)
			token.Wait()
			fmt.Println(" Sent Clear Queue command.")

		case "help":
			printBanner()

		case "exit", "quit":
			fmt.Println("Exiting CLI...")
			client.Disconnect(250)
			return

		default:
			fmt.Printf(" Unknown command '%s'. Type 'help' for available commands.\n", cmd)
		}

		fmt.Print("> ")
	}
}

func printBanner() {
	fmt.Println(`
===========================================================
  MQTT SMS Gateway Interactive CLI (Go)
===========================================================
  Commands:
    send <phone> <message>  - Send Outbound SMS
    at <AT_COMMAND>        - Send raw AT command to SIM800C
    reboot                  - Remote Reboot ESP32 Gateway
    clear                   - Clear Gateway Outbound SMS Queue
    help                    - Show this help menu
    exit                    - Quit CLI
===========================================================`)
}
