// World weather for Mimea plants (Mimea/Foliage and the MimeaWind.hlsl Custom Function): one per scene. Sets the
// global shader values _MimeaFlowDir, _MimeaWind, _MimeaWater, _MimeaWater2. Model and sources: integrations/WIND.md.
// Copy the Runtime/ folder into Assets/ (not into an Editor folder).
using UnityEngine;

[ExecuteAlways]
public class MimeaWeather : MonoBehaviour
{
    public enum Sea { CalmLagoon, ReefFlat, ExposedMonsoonCoast, TidalChannel, Custom }

    [Range(0, 12)] public float beaufort = 4;
    [Tooltip("Direction the wind and water flow toward, degrees from +X toward +Z (world)")]
    public float directionDeg = 0;
    [Range(0, 1)] public float gustiness = 0.3f;
    public Sea sea = Sea.ReefFlat;
    [Header("Custom sea (m, s, m, m/s)")]
    public float waveHeight = 0.3f, wavePeriod = 8, depth = 1.5f, current = 0.15f;
    [Tooltip("Direction the current flows toward, degrees from +X toward +Z (world); NaN = with the wind")]
    public float currentDirectionDeg = float.NaN;
    [Tooltip("Wind speed in m/s instead of the Beaufort force (NaN = use Beaufort); Jenga Dunia weather files set it")]
    public float windSpeedMps = float.NaN;
    [Header("Time")]
    [Tooltip("Drive the wind from Time below instead of the shader clock: pause, scrub or render a fixed moment")]
    public bool overrideTime;
    public float time;
    [Header("Interactors (push plants aside: footsteps, vehicles, divers)")]
    [Tooltip("Up to 4 transforms; each pushes plants within its radius")]
    public Transform[] interactors = new Transform[0];
    public float[] interactorRadius = new float[0];

    // Beaufort band midpoints, m/s at 10 m (src/flow.cpp).
    static readonly float[] BeaufortMid = { 0.1f, 0.9f, 2.5f, 4.4f, 6.7f, 9.4f, 12.3f, 15.5f, 19.0f, 22.6f, 26.5f, 30.6f, 35.0f };
    // East African coast scenarios: wave height, period, depth, current (WIND.md).
    static readonly Vector4[] Seas = { new Vector4(0.1f, 3, 2, 0.05f), new Vector4(0.3f, 8, 1.5f, 0.15f),
                                       new Vector4(1.0f, 8, 5, 0.1f), new Vector4(0.2f, 4, 4, 0.4f) };

    public static float BeaufortSpeed(float b)
    {
        b = Mathf.Clamp(b, 0, 12);
        int i = Mathf.Min(11, (int)b);
        return BeaufortMid[i] + (BeaufortMid[i + 1] - BeaufortMid[i]) * (b - i);
    }

    // Linear (Airy) waves: near-bed orbital velocity amplitude (m/s) and wavelength (m).
    public static void WaveAtBed(float height, float period, float depth, out float orbital, out float wavelength)
    {
        float g = 9.81f, T = Mathf.Max(0.5f, period), h = Mathf.Max(0.05f, depth), w = 2 * Mathf.PI / T;
        float k = w / Mathf.Sqrt(g * h);
        for (int i = 0; i < 40; ++i) k = 0.5f * (k + w * w / (g * (float)System.Math.Tanh(k * h)));
        wavelength = 2 * Mathf.PI / k;
        orbital = Mathf.PI * Mathf.Max(0, height) / (T * (float)System.Math.Sinh(k * h));
    }

    void OnEnable() => Apply();
    void OnValidate() => Apply();
    void Update()
    {
        if (transform.hasChanged) { Apply(); transform.hasChanged = false; }
        for (int k = 0; k < 4; ++k)  // interactors move every frame: world position (Unity), radius in metres
        {
            var t = k < interactors.Length ? interactors[k] : null;
            float r = t && k < interactorRadius.Length ? interactorRadius[k] : 0;
            Shader.SetGlobalVector("_MimeaInteractor" + k, t ? new Vector4(t.position.x, t.position.y, t.position.z, r) : Vector4.zero);
        }
    }

    [System.Serializable] class WWind { public float speed_mps = float.NaN, toward_deg, gustiness = 0.3f; }
    [System.Serializable] class WSea { public float wave_height_m = 0.3f, period_s = 8, depth_m = 1.5f, current_mps = 0.15f, current_toward_deg = float.NaN; }
    [System.Serializable] class WFile { public string format; public WWind wind = new WWind(); public WSea sea = new WSea(); }

    // A `mimea-weather` v1 file (Jenga Dunia). Its directions are in Mimea's frame (from +x toward +z); Unity mirrors
    // x, so an angle a becomes 180 - a here.
    public void LoadWeatherFile(string json)
    {
        var w = JsonUtility.FromJson<WFile>(json);
        windSpeedMps = w.wind.speed_mps;
        directionDeg = 180f - w.wind.toward_deg;
        gustiness = w.wind.gustiness;
        sea = Sea.Custom;
        waveHeight = w.sea.wave_height_m; wavePeriod = w.sea.period_s; depth = w.sea.depth_m; current = w.sea.current_mps;
        currentDirectionDeg = float.IsNaN(w.sea.current_toward_deg) ? float.NaN : 180f - w.sea.current_toward_deg;
        Apply();
    }

    public void Apply()
    {
        float a = directionDeg * Mathf.Deg2Rad;
        Vector4 s = sea == Sea.Custom ? new Vector4(waveHeight, wavePeriod, depth, current) : Seas[(int)sea];
        WaveAtBed(s.x, s.y, s.z, out float ub, out float L);
        Shader.SetGlobalVector("_MimeaFlowDir", new Vector4(Mathf.Cos(a), Mathf.Sin(a), 0, 0));
        float ca = float.IsNaN(currentDirectionDeg) ? a : currentDirectionDeg * Mathf.Deg2Rad;
        Shader.SetGlobalVector("_MimeaWaterDir", new Vector4(Mathf.Cos(ca), Mathf.Sin(ca), 0, 0));
        Shader.SetGlobalVector("_MimeaWind", new Vector4(float.IsNaN(windSpeedMps) ? BeaufortSpeed(beaufort) : windSpeedMps, gustiness, 0, 0));
        Shader.SetGlobalVector("_MimeaWater", new Vector4(s.w, ub, 0, 0));
        Shader.SetGlobalVector("_MimeaWater2", new Vector4(s.y, L, 0, 0));
        Shader.SetGlobalFloat("_MimeaUseTime", overrideTime ? 1 : 0);
        Shader.SetGlobalFloat("_MimeaTime", time);
    }
}
