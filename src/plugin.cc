#include <lamflow/plugin.hpp>

#include "llama_generate.hpp"
#include "prompt_source.hpp"
#include "prompt_template.hpp"
#include "text_stream_sink.hpp"

namespace lamflow_llama {
LAMFLOW_REGISTER_KERNEL(LlamaGenerate);
LAMFLOW_REGISTER_KERNEL(PromptTemplate);
LAMFLOW_REGISTER_KERNEL(PromptSource);
LAMFLOW_REGISTER_KERNEL(TextStreamSink);
}  // namespace lamflow_llama

#ifdef LAMFLOW_DEFINE_KERNEL_PLUGIN_COMPAT_EX
LAMFLOW_DEFINE_KERNEL_PLUGIN_COMPAT_EX("0.12.0", 0ULL, nullptr)
#else
LAMFLOW_DEFINE_KERNEL_PLUGIN()
#endif
