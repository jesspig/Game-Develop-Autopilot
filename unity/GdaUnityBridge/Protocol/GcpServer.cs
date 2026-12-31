using System;
using System.Collections.Generic;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using System.Threading;

namespace Gda.UnityBridge.Protocol
{
    public static class GcpToken
    {
        private static readonly char[] Hex = "0123456789abcdef".ToCharArray();

        public static string Generate()
        {
            byte[] bytes = new byte[32];
            using (RandomNumberGenerator rng = RandomNumberGenerator.Create())
            {
                rng.GetBytes(bytes);
            }
            char[] chars = new char[64];
            for (int i = 0; i < 32; ++i)
            {
                chars[i * 2] = Hex[bytes[i] >> 4];
                chars[i * 2 + 1] = Hex[bytes[i] & 0xF];
            }
            return new string(chars);
        }

        public static bool IsValid(string token)
        {
            if (token == null || token.Length != 64) return false;
            foreach (char c in token)
                if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
            return true;
        }

        public static bool ConstantTimeEquals(string left, string right)
        {
            if (left == null || right == null || left.Length != right.Length) return false;
            int diff = 0;
            for (int i = 0; i < left.Length; ++i) diff |= left[i] ^ right[i];
            return diff == 0;
        }
    }

    public sealed class GcpServer
    {
        private readonly GcpDispatcher dispatcher;
        private readonly string token;
        private readonly IPAddress address;
        private readonly SemaphoreSlim inFlight = new SemaphoreSlim(GcpConstants.MaxInFlight);
        private readonly object sync = new object();
        private readonly List<TcpClient> clients = new List<TcpClient>();
        private TcpListener listener;
        private Thread acceptThread;
        private volatile bool running;
        private int unauthenticated;
        private int connected;

        public GcpServer(GcpDispatcher dispatcher, string token, string host, int port)
        {
            this.dispatcher = dispatcher ?? throw new ArgumentNullException(nameof(dispatcher));
            if (!GcpToken.IsValid(token)) throw new ArgumentException("token must be 64 lowercase hex characters", nameof(token));
            if (host != "127.0.0.1" && host != "::1") throw new ArgumentException("only loopback binding is allowed", nameof(host));
            if (port < 0 || port > 65535) throw new ArgumentOutOfRangeException(nameof(port));
            this.token = token;
            address = IPAddress.Parse(host);
            RequestedPort = port;
        }

        public int RequestedPort { get; }
        public int Port { get; private set; }
        public string Token { get { return token; } }

        public void Start()
        {
            lock (sync)
            {
                if (running) return;
                listener = new TcpListener(address, RequestedPort);
                listener.Start();
                Port = ((IPEndPoint)listener.LocalEndpoint).Port;
                running = true;
                acceptThread = new Thread(AcceptLoop);
                acceptThread.IsBackground = true;
                acceptThread.Start();
            }
        }

        public void Stop()
        {
            lock (sync)
            {
                running = false;
                try { if (listener != null) listener.Stop(); } catch (Exception) { }
                foreach (TcpClient client in clients.ToArray())
                {
                    try { client.Close(); } catch (Exception) { }
                }
                clients.Clear();
            }
        }

        private void AcceptLoop()
        {
            while (running)
            {
                TcpClient client;
                try { client = listener.AcceptTcpClient(); }
                catch (Exception) { break; }
                lock (sync)
                {
                    if (!running) { try { client.Close(); } catch (Exception) { } break; }
                    if (connected >= GcpConstants.MaxConnections || unauthenticated >= GcpConstants.MaxUnauthenticatedConnections)
                    {
                        try { client.Close(); } catch (Exception) { }
                        continue;
                    }
                    ++connected;
                    ++unauthenticated;
                    clients.Add(client);
                }
                var thread = new Thread(() => HandleClient(client));
                thread.IsBackground = true;
                thread.Start();
            }
        }

        private void HandleClient(TcpClient client)
        {
            bool authenticated = false;
            int failures = 0;
            long deadline = GcpClock.Millis() + GcpConstants.HandshakeTimeoutMs;
            try
            {
                client.ReceiveTimeout = 1000;
                client.SendTimeout = 2000;
                NetworkStream stream = client.GetStream();
                while (running && GcpClock.Millis() < deadline)
                {
                    int limit = authenticated ? GcpConstants.MaxAuthenticatedFrame : GcpConstants.MaxUnauthenticatedFrame;
                    byte[] payload;
                    int readCode = ReadFrame(stream, limit, deadline, out payload, out bool oversize);
                    if (readCode == 0) break;
                    if (readCode < 0)
                    {
                        if (oversize)
                        {
                            JsonNode error = GcpEnvelope.Response("frame", "", "", "error",
                                authenticated ? GcpError.BackpressureExceeded : GcpError.UnsupportedVersion,
                                "frame exceeds size limit", null);
                            SendFrame(stream, error.Serialize(), GcpConstants.MaxUnauthenticatedFrame);
                        }
                        break;
                    }
                    JsonNode doc;
                    string parseError;
                    if (!JsonNode.TryParse(Encoding.UTF8.GetString(payload), out doc, out parseError) || doc.Kind != JsonKind.Object)
                    {
                        JsonNode error = GcpEnvelope.Response("frame", "", "", "error", GcpError.InvalidArguments, "invalid json frame", null);
                        SendFrame(stream, error.Serialize(), GcpConstants.MaxUnauthenticatedFrame);
                        break;
                    }
                    JsonNode kind = doc.Get("kind");
                    string kindText = kind != null && kind.Kind == JsonKind.String ? kind.AsString : "";
                    if (!authenticated)
                    {
                        if (kindText != "auth")
                        {
                            JsonNode error = GcpEnvelope.Response(Id(doc), "", "", "error", GcpError.AuthFailed, "authentication required", null);
                            SendFrame(stream, error.Serialize(), GcpConstants.MaxUnauthenticatedFrame);
                            break;
                        }
                        string supplied = AuthToken(doc);
                        if (!GcpToken.ConstantTimeEquals(supplied, token) || ++failures >= GcpConstants.MaxAuthFailures)
                        {
                            JsonNode error = GcpEnvelope.AuthResponse(Id(doc), GcpError.AuthFailed, "authentication failed");
                            SendFrame(stream, error.Serialize(), GcpConstants.MaxUnauthenticatedFrame);
                            Thread.Sleep(GcpConstants.AuthFailureBackoffMs);
                            break;
                        }
                        authenticated = true;
                        deadline = long.MaxValue;
                        lock (sync) { --unauthenticated; }
                        SendFrame(stream, GcpEnvelope.AuthResponse(Id(doc), 0, "").Serialize(), GcpConstants.MaxAuthenticatedFrame);
                        continue;
                    }
                    if (kindText != "request")
                    {
                        JsonNode error = GcpEnvelope.Response(Id(doc), "", "", "error", GcpError.InvalidType, "expected request frame", null);
                        SendFrame(stream, error.Serialize(), GcpConstants.MaxAuthenticatedFrame);
                        continue;
                    }
                    if (!inFlight.Wait(200))
                    {
                        JsonNode error = GcpEnvelope.Response(Id(doc), "", "", "error",
                            GcpError.BackpressureExceeded, "in-flight request limit exceeded", null);
                        SendFrame(stream, error.Serialize(), GcpConstants.MaxAuthenticatedFrame);
                        continue;
                    }
                    try
                    {
                        JsonNode response = dispatcher.Dispatch(doc);
                        string text = response.Serialize();
                        if (Encoding.UTF8.GetByteCount(text) > GcpConstants.MaxAuthenticatedFrame)
                        {
                            response = GcpEnvelope.Response(Id(doc), "", "", "error", GcpError.BackpressureExceeded, "response exceeds 4 MiB", null);
                            text = response.Serialize();
                        }
                        SendFrame(stream, text, GcpConstants.MaxAuthenticatedFrame);
                    }
                    finally { inFlight.Release(); }
                }
            }
            catch (Exception) { }
            finally
            {
                lock (sync)
                {
                    if (!authenticated) --unauthenticated;
                    --connected;
                    clients.Remove(client);
                }
                try { client.Close(); } catch (Exception) { }
            }
        }

        private static string Id(JsonNode doc)
        {
            JsonNode id = doc.Get("id");
            return id != null && id.Kind == JsonKind.String ? id.AsString : "";
        }

        private static string AuthToken(JsonNode doc)
        {
            JsonNode parameters = doc.Get("params");
            if (parameters == null || parameters.Kind != JsonKind.Object || parameters.Count != 1) return null;
            JsonNode value = parameters.Get("gda_token");
            return value != null && value.Kind == JsonKind.String ? value.AsString : null;
        }

        internal static int ReadFrame(NetworkStream stream, int limit, long deadline, out byte[] payload, out bool oversize)
        {
            payload = null;
            oversize = false;
            byte[] prefix = new byte[4];
            if (!ReadExact(stream, prefix, 0, 4, deadline)) return 0;
            uint length = ((uint)prefix[0] << 24) | ((uint)prefix[1] << 16) |
                          ((uint)prefix[2] << 8) | prefix[3];
            if (length == 0 || length > (uint)limit)
            {
                oversize = length > (uint)limit;
                return -1;
            }
            payload = new byte[(int)length];
            return ReadExact(stream, payload, 0, (int)length, deadline) ? 1 : 0;
        }

        private static bool ReadExact(NetworkStream stream, byte[] buffer, int offset, int count, long deadline)
        {
            int done = 0;
            while (done < count && GcpClock.Millis() < deadline)
            {
                int read = stream.Read(buffer, offset + done, count - done);
                if (read <= 0) return false;
                done += read;
            }
            return done == count;
        }

        private static bool SendFrame(NetworkStream stream, string text, int limit)
        {
            byte[] payload = Encoding.UTF8.GetBytes(text);
            if (payload.Length > limit) return false;
            byte[] frame = new byte[payload.Length + 4];
            frame[0] = (byte)((payload.Length >> 24) & 0xFF);
            frame[1] = (byte)((payload.Length >> 16) & 0xFF);
            frame[2] = (byte)((payload.Length >> 8) & 0xFF);
            frame[3] = (byte)(payload.Length & 0xFF);
            Buffer.BlockCopy(payload, 0, frame, 4, payload.Length);
            try
            {
                stream.Write(frame, 0, frame.Length);
                stream.Flush();
                return true;
            }
            catch (Exception) { return false; }
        }
    }
}

namespace Gda.UnityBridge.Protocol
{
    internal static class GcpClock
    {
        public static long Millis()
        {
            return (long)(System.Diagnostics.Stopwatch.GetTimestamp() * 1000.0 / System.Diagnostics.Stopwatch.Frequency);
        }
    }
}
