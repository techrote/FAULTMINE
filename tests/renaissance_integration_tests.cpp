#include "faultmine/source_lab.hpp"
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/mutation.hpp"
#include "faultmine/starter_operators.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace faultmine::core;
void check(bool value,const char* message) {if(!value) throw std::runtime_error(message);}
int main() {
    try {
        for(const auto name:generated_source_patterns()) {
            GeneratedSourceSpec s;s.pattern=name;s.width=37;s.height=23;
            auto a=generate_source(s),b=generate_source(s);check(a.ok()&&b.ok(),"sources generate");check(a.image==b.image,"source repeat equality");
            check(!serialize_generated_source_spec(s).empty(),"source recipe");
            SourceTransformSpec t;t.output_width=37;t.output_height=23;
            auto identity=transform_source(*a.image,t);check(identity.ok()&&identity.image==a.image,"identity transform");
            t.crop_x=3;t.crop_y=2;t.crop_width=17;t.crop_height=11;t.tiles_x=3;t.tiles_y=2;t.mirror_alternate=true;
            auto changed=transform_source(*a.image,t);check(changed.ok(),"bounded crop/tiling");
            check(!serialize_source_transform(source_identity_hex(*a.image),source_identity_hex(*changed.image),t).empty(),"transformed identity provenance");
            t.crop_width=std::numeric_limits<std::uint32_t>::max();check(!transform_source(*a.image,t).ok(),"reject overflowing crop");
        }
        GeneratedSourceSpec bad;bad.width=0;check(!generate_source(bad).ok(),"zero source dimensions rejected");
        bad.width=4097;check(!generate_source(bad).ok(),"source resource limit");bad.width=1;bad.pattern="unknown";check(!generate_source(bad).ok(),"unknown source rejected");
        const auto registry=make_default_fault_registry();OperatorRegistry frozen;
        for(const auto& d:registry.schema_registry().descriptors()) if(d.minimum_topology_mutation_policy==1) check(frozen.register_operator(d),"legacy descriptor copy");
        Genome parent;parent.root_seed={0x12345678};OperatorInstance op;op.type_id=kFaultRowOffset;op.instance_id={3,4};op.parameters={{"amount",std::int64_t{12}},{"boundary",std::string{"wrap"}}};parent.operators.push_back(op);
        for(std::uint64_t n=0;n<256;++n) {
            MutationRequest r;r.mutation_seed={0xf001};r.radius=MutationRadius::high;r.descendant_index=n;
            auto old=generate_descendant(parent,frozen,r),now=generate_descendant(parent,registry.schema_registry(),r);
            check(old.ok()&&now.ok()&&old.genome==now.genome,"v1 topology population remains exact after extension");
        }
        std::cout<<"Renaissance source and v1 catalogue compatibility contracts passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
