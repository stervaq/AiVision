#ifndef DIRECTML_DETECTOR_H
#define DIRECTML_DETECTOR_H

#include <onnxruntime_cxx_api.h>
#include <opencv2/opencv.hpp>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "postProcess.h"
#include "nodes/node_graph.h"
#include "dml_shared_frame.h"

class DmlGpuContext;

class DirectMLDetector
{
public:
    DirectMLDetector(const std::string& model_path = "", int deviceId = 0, bool cpuOnly = false);
    ~DirectMLDetector();

    std::vector<std::vector<Detection>> detectBatch(const std::vector<cv::Mat>& frames, const NodeGraph::Node& settings);
    std::vector<Detection> detectGpuSurface(const DmlSharedSurface& surface, const NodeGraph::Node& settings, bool* usedZeroCopy = nullptr);

    void dmlInferenceThread();
    void processFrame(
        const cv::Mat& detection_frame,
        const cv::Mat& source_frame = cv::Mat(),
        std::chrono::steady_clock::time_point frameTimestamp = {});
    void processFrameGpu(
        const DmlSharedSurface& surface,
        std::chrono::steady_clock::time_point frameTimestamp = {});

    bool isReady() const;

    std::chrono::duration<double, std::milli> lastInferenceTimeDML;
    std::chrono::duration<double, std::milli> lastPreprocessTimeDML;
    std::chrono::duration<double, std::milli> lastCopyTimeDML;
    std::chrono::duration<double, std::milli> lastPostprocessTimeDML;
    std::chrono::duration<double, std::milli> lastNmsTimeDML;

    std::atomic<uint64_t> zeroCopyFramesTotal{ 0 };
    std::atomic<uint64_t> gpuUploadFramesTotal{ 0 };
    std::atomic<uint64_t> cpuFallbackFramesTotal{ 0 };
    std::atomic<uint64_t> zeroCopyErrorsTotal{ 0 };
    std::atomic<bool> activeFp16Precision{ false };

    std::condition_variable inferenceCV;
    std::atomic<bool> shouldExit = false;

private:
    Ort::Env env;
    std::unique_ptr<DmlGpuContext> gpu_context;
    Ort::Session session{ nullptr };
    Ort::AllocatorWithDefaultOptions allocator;
    std::atomic<bool> model_ready = false;
    bool using_directml_provider = false;
    bool using_gpu_io_binding = false;
    bool logged_first_zero_copy = false;
    bool logged_first_zero_copy_error = false;
    ONNXTensorElementDataType model_input_type = ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT;

    std::string input_name;
    std::string output_name;
    std::vector<std::string> output_names;
    std::vector<const char*> output_name_ptrs;
    std::vector<int64_t> input_shape;
    bool sunpoint_raw_output = false;
    int heat_output_index = -1;
    int box_output_index = -1;
    int offset_output_index = -1;
    int model_input_h = -1;
    int model_input_w = -1;
    bool model_input_static = false;
    int device_id = 0;
    bool cpu_only = false;
    std::string loaded_model_path;

    std::vector<float> input_tensor_values;
    std::vector<uint16_t> input_tensor_fp16_values;
    cv::Mat preprocessBgrBuffer;
    cv::Mat preprocessResizeBuffer;
    cv::Mat preprocessFloatBuffer;
    cv::Mat preprocessGrayResizeBuffer;
    cv::Mat preprocessGrayFloatBuffer;
    std::vector<std::vector<float>> outputFp32Scratch;

    std::mutex inferenceMutex;
    bool frameReady = false;
    NodeGraph::FrameStream currentGraphFrame;

    bool initializeModel(const std::string& model_path);
    bool tryInitializeModel(
        const std::string& model_path,
        const void* memoryData,
        size_t memorySize,
        bool useDirectML,
        GraphOptimizationLevel graphOptimizationLevel,
        const char* providerLabel,
        std::string* error);
    Ort::SessionOptions createSessionOptions(
        bool useDirectML,
        GraphOptimizationLevel graphOptimizationLevel);
    void preprocessFrameToTensor(const cv::Mat& frame, float* dst, int target_w, int target_h);
    std::vector<std::vector<Detection>> decodeOutputs(
        std::vector<Ort::Value>& output_tensors,
        size_t batch_size,
        int target_w,
        int target_h,
        const std::vector<std::pair<int, int>>& orig_sizes,
        const NodeGraph::Node& settings,
        std::chrono::duration<double, std::milli>& nmsTimeOut);
    Ort::MemoryInfo memory_info;
    Ort::MemoryInfo cpu_output_memory_info;
#if !defined(USE_CUDA) && defined(AIMBOT_HAS_DIRECTML_EX)
    std::unique_ptr<Ort::IoBinding> io_binding_;
    Ort::Value bound_gpu_input_{ nullptr };
    size_t bound_batch_ = 0;
    int bound_w_ = 0;
    int bound_h_ = 0;
    uint64_t bound_tensor_gen_ = 0;
    bool ensureGpuIoBinding(size_t batchSize, int targetW, int targetH, size_t byteSize);
#endif
};

#endif // DIRECTML_DETECTOR_H
